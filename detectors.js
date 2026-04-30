/* Veritas detection algorithms — vanilla JS */

// ---------- Document: n-gram shingling + Jaccard ----------
function tokenizeWords(t){
  return (t||"").toLowerCase().replace(/[^a-z0-9\s]/g," ").split(/\s+/).filter(Boolean);
}
function shingles(tokens, n=3){
  const s = new Set();
  for(let i=0;i<=tokens.length-n;i++) s.add(tokens.slice(i,i+n).join(" "));
  return s;
}
function jaccard(a,b){
  if(!a.size && !b.size) return 0;
  let inter=0;
  for(const x of a) if(b.has(x)) inter++;
  const uni = a.size + b.size - inter;
  return uni? inter/uni : 0;
}
function detectDocument(a,b){
  const ta = tokenizeWords(a), tb = tokenizeWords(b);
  const sa = shingles(ta), sb = shingles(tb);
  const j = jaccard(sa,sb);
  let shared=0; for(const x of sa) if(sb.has(x)) shared++;
  return {
    score: Math.round(j*100),
    metrics: {
      "Jaccard": j.toFixed(3),
      "Shared 3-grams": shared,
      "Tokens A": ta.length,
      "Tokens B": tb.length,
    }
  };
}

// ---------- Code: tokenize + normalize + LCS ----------
const KEYWORDS = new Set("if else for while do switch case break continue return function var let const class new this import export from as int float double char void public private protected static struct typedef include def lambda try catch finally throw await async yield in is not and or null true false None True False".split(" "));
function tokenizeCode(src){
  const toks=[];
  const re = /\/\/.*|\/\*[\s\S]*?\*\/|#.*|"(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*'|\d+(?:\.\d+)?|[A-Za-z_]\w*|[{}()\[\];,.<>+\-*/%=!&|^~?:]/g;
  let m;
  while((m=re.exec(src))!==null){
    let t=m[0];
    if(t.startsWith("//")||t.startsWith("/*")||t.startsWith("#")) continue;
    if(/^["']/.test(t)) toks.push("STR");
    else if(/^\d/.test(t)) toks.push("NUM");
    else if(/^[A-Za-z_]/.test(t)) toks.push(KEYWORDS.has(t)?t:"ID");
    else toks.push(t);
  }
  return toks;
}
function lcsLength(a,b){
  const n=a.length,m=b.length;
  if(!n||!m) return 0;
  let prev=new Uint16Array(m+1), curr=new Uint16Array(m+1);
  for(let i=1;i<=n;i++){
    for(let j=1;j<=m;j++){
      curr[j]= a[i-1]===b[j-1] ? prev[j-1]+1 : Math.max(prev[j],curr[j-1]);
    }
    [prev,curr]=[curr,prev];
    curr.fill(0);
  }
  return prev[m];
}
function detectCode(a,b){
  const ta=tokenizeCode(a), tb=tokenizeCode(b);
  const lcs = lcsLength(ta,tb);
  const denom = Math.max(ta.length,tb.length)||1;
  const score = lcs/denom;
  return {
    score: Math.round(score*100),
    metrics: {
      "LCS length": lcs,
      "Tokens A": ta.length,
      "Tokens B": tb.length,
      "Coverage": (score*100).toFixed(1)+"%",
    }
  };
}

// ---------- AI: entropy + bigram uniqueness + variance ----------
function shannonEntropy(s){
  if(!s) return 0;
  const f={}; for(const c of s) f[c]=(f[c]||0)+1;
  const n=s.length; let h=0;
  for(const k in f){ const p=f[k]/n; h -= p*Math.log2(p); }
  return h;
}
function detectAI(text){
  const t=(text||"").trim();
  if(t.length<40) return {score:0, metrics:{"Status":"Need more text"}};
  const words=tokenizeWords(t);
  const sentences=t.split(/[.!?]+/).map(s=>s.trim()).filter(Boolean);
  const lens=sentences.map(s=>s.split(/\s+/).length);
  const mean=lens.reduce((a,b)=>a+b,0)/lens.length;
  const variance=lens.reduce((a,b)=>a+(b-mean)**2,0)/lens.length;
  // bigram uniqueness
  const bigrams=new Set();
  for(let i=0;i<words.length-1;i++) bigrams.add(words[i]+" "+words[i+1]);
  const uniqueness = words.length>1 ? bigrams.size/(words.length-1) : 1;
  const entropy = shannonEntropy(t);

  // Heuristic: AI text tends to have low variance, high uniqueness, mid entropy
  const varScore = Math.max(0, 1 - variance/80);          // low variance => higher
  const uniScore = Math.min(1, uniqueness*1.05);          // high uniqueness => higher
  const entScore = 1 - Math.min(1, Math.abs(entropy-4.3)/2);
  const ai = (varScore*0.45 + uniScore*0.30 + entScore*0.25);

  return {
    score: Math.round(ai*100),
    metrics: {
      "Entropy (bits/char)": entropy.toFixed(2),
      "Bigram uniqueness": uniqueness.toFixed(2),
      "Sentence variance": variance.toFixed(1),
      "Sentences": sentences.length,
    }
  };
}

window.Veritas = { detectDocument, detectCode, detectAI };
