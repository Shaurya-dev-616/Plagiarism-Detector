/*
 * ai_detection.c  — Improved AI-generated text detector
 *
 * Heuristics used:
 *  1. Shannon entropy          – AI text tends to be slightly lower entropy
 *  2. Unique-bigram ratio      – AI repeats phrase patterns more
 *  3. Avg sentence length      – AI sentences are often uniformly medium-length
 *  4. Sentence-length variance – low variance → more "robotic" cadence
 *  5. Punctuation density      – AI underuses punctuation like em-dashes, colons
 *
 * Scoring: each heuristic contributes a weighted score; final verdict is
 * "AI Likely" when the weighted sum exceeds a calibrated threshold.
 *
 * Compile: gcc -O2 -lm -o ai_detection ai_detection.c
 * Usage  : ./ai_detection <document.txt>
 */

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <ctype.h>

/* ── 1. Shannon entropy ─────────────────────────────────────────────────── */
static double calculate_shannon_entropy(const char *text) {
    int freq[256] = {0};
    int len = 0;

    for (int i = 0; text[i] != '\0'; i++) {
        freq[(unsigned char)text[i]]++;
        len++;
    }
    if (len == 0) return 0.0;

    double entropy = 0.0;
    for (int i = 0; i < 256; i++) {
        if (freq[i] > 0) {
            double p = (double)freq[i] / len;
            entropy -= p * log2(p);
        }
    }
    return entropy;
}

/* ── 2. Unique-bigram ratio ─────────────────────────────────────────────── */
static unsigned long hash_bigram(const char *w1, const char *w2) {
    unsigned long h = 5381;
    for (int i = 0; w1[i]; i++) h = ((h << 5) + h) + (unsigned char)w1[i];
    h = ((h << 5) + h) + ' ';
    for (int i = 0; w2[i]; i++) h = ((h << 5) + h) + (unsigned char)w2[i];
    return h;
}

static int cmp_ulong(const void *a, const void *b) {
    unsigned long ua = *(const unsigned long *)a;
    unsigned long ub = *(const unsigned long *)b;
    return (ua > ub) - (ua < ub);
}

/*
 * Returns the ratio of unique bigrams to total bigrams.
 * A ratio close to 1.0 means very little phrase repetition (human-like).
 * AI text often reuses phrasing → lower ratio.
 */
static double unique_bigram_ratio(const char *text) {
    int len = (int)strlen(text);
    char *copy = malloc(len + 1);
    if (!copy) return 0.0;
    strcpy(copy, text);

    /* collect words — store pointers into copy */
    int cap = len / 3 + 16;
    char **words = malloc(sizeof(char *) * cap);
    if (!words) { free(copy); return 0.0; }
    int wc = 0;

    char *tok = strtok(copy, " \t\n\r.,;:!?\"'()[]{}");
    while (tok) {
        if (wc >= cap) {
            cap *= 2;
            words = realloc(words, sizeof(char *) * cap);
        }
        words[wc++] = tok;
        tok = strtok(NULL, " \t\n\r.,;:!?\"'()[]{}");
    }

    if (wc < 2) { free(copy); free(words); return 1.0; }

    unsigned long *bigrams = malloc(sizeof(unsigned long) * wc);
    int bc = 0;
    for (int i = 0; i < wc - 1; i++)
        bigrams[bc++] = hash_bigram(words[i], words[i + 1]);

    qsort(bigrams, bc, sizeof(unsigned long), cmp_ulong);

    int unique = 1;
    for (int i = 1; i < bc; i++)
        if (bigrams[i] != bigrams[i - 1]) unique++;

    double ratio = (double)unique / bc;

    free(bigrams);
    free(words);
    free(copy);
    return ratio;
}

/* ── 3 & 4. Sentence-length stats ─────────────────────────────────────── */
/*
 * Splits on '.', '!', '?' and collects per-sentence word counts.
 * Returns average and (by pointer) standard deviation.
 *
 * AI text tends to have:
 *   - Average sentence length ≈ 18-25 words  (very consistent)
 *   - Low std-dev (< 8 words)
 */
static double sentence_length_stats(const char *text, double *out_stddev) {
    /* count words per sentence */
    int cap = 256;
    int *lens = malloc(sizeof(int) * cap);
    int sc = 0, wc = 0;

    for (int i = 0; text[i]; i++) {
        if (isalpha((unsigned char)text[i])) {
            /* skip rest of word */
            while (text[i] && !isspace((unsigned char)text[i]) &&
                   text[i] != '.' && text[i] != '!' && text[i] != '?')
                i++;
            wc++;
        }
        if (text[i] == '.' || text[i] == '!' || text[i] == '?') {
            if (wc > 0) {
                if (sc >= cap) {
                    cap *= 2;
                    lens = realloc(lens, sizeof(int) * cap);
                }
                lens[sc++] = wc;
                wc = 0;
            }
        }
    }
    if (wc > 0) {                /* last sentence without terminal punctuation */
        if (sc >= cap) lens = realloc(lens, sizeof(int) * (cap + 1));
        lens[sc++] = wc;
    }

    if (sc == 0) { free(lens); *out_stddev = 0.0; return 0.0; }

    double sum = 0.0;
    for (int i = 0; i < sc; i++) sum += lens[i];
    double avg = sum / sc;

    double var = 0.0;
    for (int i = 0; i < sc; i++) {
        double d = lens[i] - avg;
        var += d * d;
    }
    *out_stddev = sqrt(var / sc);

    free(lens);
    return avg;
}

/* ── 5. Punctuation density ─────────────────────────────────────────────── */
/*
 * Ratio of "rich" punctuation marks (,:;—…) to total characters.
 * AI text tends to use fewer of these → lower density.
 */
static double punctuation_density(const char *text) {
    int rich = 0, total = 0;
    for (int i = 0; text[i]; i++) {
        total++;
        char c = text[i];
        if (c == ',' || c == ':' || c == ';' || c == '-' ||
            c == '(' || c == ')' || c == '"' || c == '\'')
            rich++;
    }
    return total == 0 ? 0.0 : (double)rich / total;
}

/* ── Main detection logic ─────────────────────────────────────────────── */
/*
 * Weighted scoring rubric (higher score → more AI-like):
 *
 *  Entropy         < 3.8          → +2   (was incorrectly < 4.0 before)
 *                  3.8 – 4.3     → +1
 *  Bigram ratio    < 0.75         → +2
 *                  0.75 – 0.88   → +1
 *  Sentence stddev < 5            → +2   (very uniform → robotic)
 *                  5 – 9         → +1
 *  Avg sent length 18 – 25        → +1   (suspiciously "medium")
 *  Punct density   < 0.030        → +2
 *                  0.030 – 0.050 → +1
 *
 *  Verdict: score >= 5 → "AI Likely"
 */
void detect_ai_generated(const char *text) {
    double entropy   = calculate_shannon_entropy(text);
    double ubr       = unique_bigram_ratio(text);
    double stddev    = 0.0;
    double avg_sent  = sentence_length_stats(text, &stddev);
    double punct     = punctuation_density(text);

    int score = 0;

    /* entropy */
    if      (entropy < 3.8)              score += 2;
    else if (entropy < 4.3)              score += 1;

    /* bigram uniqueness */
    if      (ubr < 0.75)                 score += 2;
    else if (ubr < 0.88)                 score += 1;

    /* sentence-length variance */
    if      (stddev < 5.0)               score += 2;
    else if (stddev < 9.0)               score += 1;

    /* average sentence length in "AI sweet-spot" */
    if (avg_sent >= 18.0 && avg_sent <= 25.0) score += 1;

    /* punctuation density */
    if      (punct < 0.030)              score += 2;
    else if (punct < 0.050)              score += 1;

    int ai_likely = (score >= 5);

    printf("=== AI Detection Results ===\n");
    printf("Shannon Entropy         : %.4f  (human ~4.0-5.0, AI ~3.5-4.3)\n", entropy);
    printf("Unique Bigram Ratio     : %.4f  (human >0.88, AI <0.75)\n", ubr);
    printf("Avg Sentence Length     : %.1f words\n", avg_sent);
    printf("Sentence Length Std-Dev : %.2f  (human >9, AI <5)\n", stddev);
    printf("Punctuation Density     : %.4f  (human >0.05, AI <0.03)\n", punct);
    printf("Weighted Score          : %d/9\n", score);
    printf("Verdict                 : %s\n", ai_likely ? "AI LIKELY" : "Probably Human");
}

/* ── File I/O ──────────────────────────────────────────────────────────── */
static char *read_file(const char *filename) {
    FILE *f = fopen(filename, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long length = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *buf = malloc(length + 1);
    if (buf) {
        fread(buf, 1, length, f);
        buf[length] = '\0';
    }
    fclose(f);
    return buf;
}

int main(int argc, char *argv[]) {
    if (argc < 2) {
        fprintf(stderr, "Usage: %s <document.txt>\n", argv[0]);
        return 1;
    }
    char *text = read_file(argv[1]);
    if (!text) {
        fprintf(stderr, "Error: cannot read '%s'\n", argv[1]);
        return 1;
    }
    detect_ai_generated(text);
    free(text);
    return 0;
}
