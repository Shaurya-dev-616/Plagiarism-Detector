/*
 * document_plagiarism.c — Improved document similarity checker
 *
 * Improvements over original:
 *  - Dynamic word-list allocation (no 1000-word hard cap)
 *  - Stopword removal before Jaccard (common words inflated similarity)
 *  - Correct unique-word deduplication using sort + linear scan (was O(n²) and buggy)
 *  - Cosine TF similarity added alongside Jaccard for a blended score
 *  - Fixed memory leak: tokenize now copies each token independently of strtok buffer
 *
 * Compile: gcc -O2 -lm -o document_plagiarism document_plagiarism.c
 * Usage  : ./document_plagiarism <file1.txt> <file2.txt>
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>

/* ── Stopword list ─────────────────────────────────────────────────────── */
static const char *STOPWORDS[] = {
    "a","an","the","is","are","was","were","be","been","being",
    "have","has","had","do","does","did","will","would","shall","should",
    "may","might","must","can","could","to","of","in","on","at","by",
    "for","with","about","against","between","into","through","during",
    "before","after","above","below","from","up","down","out","off","over",
    "under","again","further","then","once","and","but","or","nor","so",
    "yet","both","either","neither","not","only","own","same","than","too",
    "very","just","it","its","this","that","these","those","i","we","you",
    "he","she","they","them","their","what","which","who","whom","how",
    "all","each","few","more","most","other","some","such","no","any",
    NULL
};

static int is_stopword(const char *w) {
    for (int i = 0; STOPWORDS[i]; i++)
        if (strcmp(w, STOPWORDS[i]) == 0) return 1;
    return 0;
}

/* ── Utilities ─────────────────────────────────────────────────────────── */
static void to_lower(char *s) {
    for (; *s; s++) *s = (char)tolower((unsigned char)*s);
}

static int cmp_str(const void *a, const void *b) {
    return strcmp(*(const char **)a, *(const char **)b);
}

/* ── Tokenizer ─────────────────────────────────────────────────────────── */
/*
 * Splits text on delimiters, lowercases, removes stopwords.
 * Returns a heap-allocated array of heap-allocated strings.
 * *count is set to the number of tokens returned.
 * Caller must free each string and then the array.
 *
 * Fixes vs original:
 *  - No MAX_WORDS cap — grows dynamically
 *  - Tokens are strdup'd independently, not pointers into a freed buffer
 */
static char **tokenize(const char *text, int *count) {
    static const char *DELIM = " \t\n\r.,!?;:\"'()-[]{}";

    int   cap   = 256;
    char **words = malloc(sizeof(char *) * cap);
    int   wc    = 0;

    /* work on a copy so strtok doesn't mutate the original */
    char *copy = strdup(text);
    char *tok  = strtok(copy, DELIM);

    while (tok) {
        char *w = strdup(tok);   /* own copy, independent of `copy` buffer */
        to_lower(w);

        /* skip empty strings and stopwords */
        if (w[0] != '\0' && !is_stopword(w)) {
            if (wc >= cap) {
                cap *= 2;
                words = realloc(words, sizeof(char *) * cap);
            }
            words[wc++] = w;
        } else {
            free(w);
        }

        tok = strtok(NULL, DELIM);
    }

    free(copy);
    *count = wc;
    return words;
}

/* ── Deduplication ─────────────────────────────────────────────────────── */
/*
 * Sort → linear unique scan.  O(n log n), correct.
 *
 * Original was O(n²) and had a subtle bug: it compared words[i] against
 * words[0..unique-1] while also overwriting that range, causing words to
 * be compared against themselves after being moved.
 *
 * After this call the array has `return-value` valid entries at [0..ret-1].
 * Duplicate pointers are freed.
 */
static int deduplicate(char **words, int len) {
    if (len == 0) return 0;

    qsort(words, len, sizeof(char *), cmp_str);

    int unique = 0;
    for (int i = 0; i < len; i++) {
        if (unique == 0 || strcmp(words[i], words[unique - 1]) != 0) {
            words[unique++] = words[i];
        } else {
            free(words[i]);
            words[i] = NULL;
        }
    }
    return unique;
}

/* ── Jaccard similarity (set-based) ───────────────────────────────────── */
/*
 * Jaccard(A, B) = |A ∩ B| / |A ∪ B|
 * Both arrays must be sorted and deduplicated (deduplicate() ensures this).
 */
static double jaccard(char **w1, int l1, char **w2, int l2) {
    /* merge-style intersection count */
    int intersect = 0, i = 0, j = 0;
    while (i < l1 && j < l2) {
        int c = strcmp(w1[i], w2[j]);
        if      (c < 0) i++;
        else if (c > 0) j++;
        else { intersect++; i++; j++; }
    }
    int union_sz = l1 + l2 - intersect;
    return union_sz == 0 ? 0.0 : (double)intersect / union_sz * 100.0;
}

/* ── TF-cosine similarity ──────────────────────────────────────────────── */
/*
 * Builds a shared vocabulary from both word lists (after dedup+sort),
 * then computes raw-frequency vectors and their cosine similarity.
 *
 * This catches cases where Jaccard is fooled by large vocabulary overlap
 * but very different word frequencies.
 *
 * raw_words / raw_len are the pre-dedup token arrays (for counting freqs).
 * uniq_* / uniq_len are the post-dedup sorted arrays (for vocabulary).
 */
static double cosine_similarity(
    char **raw1, int raw_len1, char **uniq1, int uniq_len1,
    char **raw2, int raw_len2, char **uniq2, int uniq_len2)
{
    /* build unified sorted vocabulary via merge */
    int vocab_cap = uniq_len1 + uniq_len2;
    char **vocab  = malloc(sizeof(char *) * vocab_cap);
    int   vsize   = 0;
    int   i = 0, j = 0;

    while (i < uniq_len1 || j < uniq_len2) {
        int take1 = (j >= uniq_len2) ||
                    (i < uniq_len1 && strcmp(uniq1[i], uniq2[j]) <= 0);
        char *word = take1 ? uniq1[i++] : uniq2[j++];
        
        /* skip duplicates from both lists */
        if (vsize == 0 || strcmp(vocab[vsize-1], word) != 0) {
            vocab[vsize++] = word;
        }
    }

    double *v1 = calloc(vsize, sizeof(double));
    double *v2 = calloc(vsize, sizeof(double));

    /* count frequencies using binary search */
    for (int k = 0; k < raw_len1; k++) {
        /* binary search in vocab */
        int lo = 0, hi = vsize - 1;
        while (lo <= hi) {
            int mid = (lo + hi) / 2;
            int c   = strcmp(raw1[k], vocab[mid]);
            if      (c < 0) hi = mid - 1;
            else if (c > 0) lo = mid + 1;
            else { v1[mid]++; break; }
        }
    }
    for (int k = 0; k < raw_len2; k++) {
        int lo = 0, hi = vsize - 1;
        while (lo <= hi) {
            int mid = (lo + hi) / 2;
            int c   = strcmp(raw2[k], vocab[mid]);
            if      (c < 0) hi = mid - 1;
            else if (c > 0) lo = mid + 1;
            else { v2[mid]++; break; }
        }
    }

    double dot = 0.0, norm1 = 0.0, norm2 = 0.0;
    for (int k = 0; k < vsize; k++) {
        dot   += v1[k] * v2[k];
        norm1 += v1[k] * v1[k];
        norm2 += v2[k] * v2[k];
    }

    free(v1);
    free(v2);
    free(vocab);
    
    if (norm1 == 0.0 || norm2 == 0.0) return 0.0;
    return (dot / (sqrt(norm1) * sqrt(norm2))) * 100.0;
}

/* ── File I/O ──────────────────────────────────────────────────────────── */
static char *read_file(const char *filename) {
    FILE *f = fopen(filename, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *buf = malloc(sz + 1);
    if (buf) { 
        fread(buf, 1, sz, f); 
        buf[sz] = '\0'; 
    }
    fclose(f);
    return buf;
}

/* ── Main ─────────────────────────────────────────────────────────────── */
int main(int argc, char *argv[]) {
    if (argc < 3) {
        fprintf(stderr, "Usage: %s <file1.txt> <file2.txt>\n", argv[0]);
        return 1;
    }

    char *doc1 = read_file(argv[1]);
    char *doc2 = read_file(argv[2]);
    if (!doc1 || !doc2) {
        fprintf(stderr, "Error reading files.\n");
        free(doc1);
        free(doc2);
        return 1;
    }

    /* tokenize (raw, for frequency counting) */
    int raw_len1, raw_len2;
    char **raw1 = tokenize(doc1, &raw_len1);
    char **raw2 = tokenize(doc2, &raw_len2);

    /* deduplicate (sorts in place, frees duplicates) */
    /* we need to keep raw arrays intact for cosine, so dedup copies */
    char **uniq1 = malloc(sizeof(char *) * raw_len1);
    char **uniq2 = malloc(sizeof(char *) * raw_len2);
    
    for (int i = 0; i < raw_len1; i++) 
        uniq1[i] = raw1[i]; /* shallow copy */
    for (int i = 0; i < raw_len2; i++) 
        uniq2[i] = raw2[i];

    int uniq_len1 = deduplicate(uniq1, raw_len1);
    int uniq_len2 = deduplicate(uniq2, raw_len2);

    /* similarities */
    double jac  = jaccard(uniq1, uniq_len1, uniq2, uniq_len2);
    double cos  = cosine_similarity(raw1, raw_len1, uniq1, uniq_len1,
                                    raw2, raw_len2, uniq2, uniq_len2);
    double blended = 0.5 * jac + 0.5 * cos;

    printf("=== Document Similarity ===\n");
    printf("Jaccard Similarity  : %.2f%%  (set overlap after stopword removal)\n", jac);
    printf("Cosine TF Similarity: %.2f%%  (frequency-weighted)\n", cos);
    printf("Blended Score       : %.2f%%\n", blended);

    /* free raw word arrays (uniq1/uniq2 point into same strings) */
    for (int i = 0; i < raw_len1; i++) 
        free(raw1[i]);
    for (int i = 0; i < raw_len2; i++) 
        free(raw2[i]);
    free(raw1);
    free(raw2);
    free(uniq1);
    free(uniq2);
    free(doc1);
    free(doc2);

    return 0;
}