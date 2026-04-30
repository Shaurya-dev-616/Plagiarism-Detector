from flask import Flask, render_template, request, jsonify, send_from_directory
from flask_cors import CORS
import re
import os
import subprocess
import tempfile
import platform

app = Flask(__name__, static_folder='../veritas-html', template_folder='../veritas-html')
CORS(app)

CODE_KEYWORDS = {
    'def', 'class', 'return', 'if', 'else', 'elif', 'for', 'while',
    'import', 'from', 'in', 'and', 'or', 'not', 'break', 'continue',
    'switch', 'case', 'default', 'public', 'private', 'protected',
    'static', 'void', 'int', 'long', 'float', 'double', 'char', 'bool',
    'true', 'false', 'const', 'let', 'var', 'new', 'try', 'except',
    'finally', 'with', 'as', 'pass', 'lambda', 'this', 'super'
}

WORD_SPLIT_RE = re.compile(r"[^A-Za-z0-9_]+")
TEXT_SPLIT_RE = re.compile(r"[^A-Za-z0-9']+")


def tokenize_code(text):
    tokens = []
    raw_tokens = [tok for tok in WORD_SPLIT_RE.split(text) if tok]
    identifier_map = {}
    next_id = 1

    for tok in raw_tokens:
        lower_tok = tok.lower()
        if lower_tok in CODE_KEYWORDS:
            tokens.append(f"KW_{lower_tok}")
        elif tok.isdigit():
            tokens.append('NUM')
        else:
            if tok not in identifier_map:
                identifier_map[tok] = f"ID_{next_id}"
                next_id += 1
            tokens.append(identifier_map[tok])
    return tokens


def tokenize_text(text):
    words = [word.lower() for word in TEXT_SPLIT_RE.split(text) if word]
    return words


def longest_common_subsequence(seq1, seq2):
    n, m = len(seq1), len(seq2)
    if n == 0 or m == 0:
        return 0
    dp = [[0] * (m + 1) for _ in range(n + 1)]
    for i in range(1, n + 1):
        for j in range(1, m + 1):
            if seq1[i - 1] == seq2[j - 1]:
                dp[i][j] = dp[i - 1][j - 1] + 1
            else:
                dp[i][j] = max(dp[i - 1][j], dp[i][j - 1])
    return dp[n][m]


def compute_code_similarity(text1, text2):
    tokens1 = tokenize_code(text1)
    tokens2 = tokenize_code(text2)
    if not tokens1 or not tokens2:
        return 0.0
    lcs_len = longest_common_subsequence(tokens1, tokens2)
    max_len = max(len(tokens1), len(tokens2))
    return (lcs_len / max_len) * 100.0


def compute_document_similarity_detailed(text1, text2):
    """
    Calls the compiled C program and returns detailed metrics.
    Falls back to Python implementation if C program fails.
    """
    try:
        # Get the directory where app.py is located
        app_dir = os.path.dirname(os.path.abspath(__file__))
        exe_path = os.path.join(app_dir, 'document_plagiarism.exe')
        
        # Check if the executable exists
        if not os.path.exists(exe_path):
            raise FileNotFoundError(f"document_plagiarism.exe not found at {exe_path}")
        
        # Create temporary files
        with tempfile.NamedTemporaryFile(mode='w', suffix='.txt', delete=False, encoding='utf-8') as f1:
            f1.write(text1)
            temp_file1 = f1.name
        
        with tempfile.NamedTemporaryFile(mode='w', suffix='.txt', delete=False, encoding='utf-8') as f2:
            f2.write(text2)
            temp_file2 = f2.name
        
        try:
            # Call the C program
            result = subprocess.run(
                [exe_path, temp_file1, temp_file2],
                capture_output=True,
                text=True,
                timeout=10
            )
            
            # Parse the output to extract all metrics
            metrics = {}
            blended_score = 0.0
            
            for line in result.stdout.split('\n'):
                if 'Jaccard Similarity' in line:
                    score_str = line.split(':')[1].strip().split('%')[0]
                    metrics['Jaccard'] = f"{float(score_str):.2f}%"
                elif 'Cosine TF Similarity' in line:
                    score_str = line.split(':')[1].strip().split('%')[0]
                    metrics['Cosine TF'] = f"{float(score_str):.2f}%"
                elif 'Blended Score' in line:
                    score_str = line.split(':')[1].strip().split('%')[0]
                    blended_score = float(score_str)
                    metrics['Blended'] = f"{blended_score:.2f}%"
            
            return blended_score, metrics
        
        finally:
            # Clean up temporary files
            try:
                os.unlink(temp_file1)
                os.unlink(temp_file2)
            except:
                pass
    
    except Exception as e:
        # Fallback to Python implementation if C program fails
        print(f"Warning: C program failed ({e}), using Python implementation")
        words1 = tokenize_text(text1)
        words2 = tokenize_text(text2)
        set1 = set(words1)
        set2 = set(words2)
        if not set1 and not set2:
            return 0.0, {"Jaccard": "0.00%"}
        intersection = len(set1 & set2)
        union = len(set1 | set2)
        score = (intersection / union) * 100.0 if union > 0 else 0.0
        return score, {"Jaccard": f"{score:.2f}%"}


def compute_document_similarity(text1, text2):
    """Wrapper for backward compatibility - returns just the score"""
    score, _ = compute_document_similarity_detailed(text1, text2)
    return score


@app.route('/')
def index():
    return send_from_directory('../veritas-html', 'index.html')

@app.route('/<path:filename>')
def serve_static(filename):
    return send_from_directory('../veritas-html', filename)


@app.route('/detect', methods=['POST'])
def detect():
    detection_type = request.form.get('detection_type', '').lower()
    file1_content = request.form.get('file1_content', '')
    file2_content = request.form.get('file2_content', '')
    file1_name = request.form.get('file1_name', 'file1')
    file2_name = request.form.get('file2_name', 'file2')

    if not file1_content or not file2_content:
        return jsonify(success=False, error='Both files must be uploaded and read successfully')

    if detection_type == 'code':
        score = compute_code_similarity(file1_content, file2_content)
        label = 'Code'
        metrics = {"Similarity": f"{score:.2f}%"}
    else:
        score, metrics = compute_document_similarity_detailed(file1_content, file2_content)
        label = 'Document'

    return jsonify(
        success=True,
        detection_type=label,
        file1=file1_name,
        file2=file2_name,
        result=f'{score:.2f}%',
        metrics=metrics
    )


if __name__ == '__main__':
    app.run(host='127.0.0.1', port=5000, debug=True)
