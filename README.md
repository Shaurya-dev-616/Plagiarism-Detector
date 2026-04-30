# Veritas — Plagiarism Detector (HTML/CSS/JS)

A zero-build, pure HTML + CSS + vanilla JavaScript version of Veritas.

## Run
Just open `index.html` in any modern browser. No install, no server needed.

(Optional) For the cleanest experience serve it locally:
```
python3 -m http.server 8000
```
then visit http://localhost:8000

## Features
- **Document mode** — n-gram shingling + Jaccard similarity
- **Code mode** — tokenized LCS (variable renames don't fool it)
- **AI mode** — Shannon entropy + bigram uniqueness + sentence variance

## Files
- `index.html` — markup
- `styles.css` — design system and layout
- `detectors.js` — algorithms
- `app.js` — UI wiring (tabs, dropzones, gauges)
