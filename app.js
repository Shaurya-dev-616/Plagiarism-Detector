// Tabs
document.querySelectorAll(".tab").forEach(btn=>{
  btn.addEventListener("click",()=>{
    document.querySelectorAll(".tab").forEach(t=>t.classList.remove("active"));
    document.querySelectorAll(".panel").forEach(p=>p.classList.remove("active"));
    btn.classList.add("active");
    document.getElementById("panel-"+btn.dataset.tab).classList.add("active");
  });
});

// Dropzones for document mode
document.querySelectorAll(".dropzone").forEach(dz=>{
  const target = document.getElementById(dz.dataset.target);
  const input = document.createElement("input");
  input.type = "file";
  input.accept = ".txt,.md,.csv,.json,.html,.js,.py,.java,.c,.cpp";
  input.style.display = "none";
  dz.appendChild(input);
  dz.addEventListener("click", ()=> input.click());
  input.addEventListener("change", e=>{
    const f = e.target.files[0]; if(!f) return;
    const r = new FileReader();
    r.onload = () => target.value = r.result;
    r.readAsText(f);
  });
  ["dragenter","dragover"].forEach(ev=>dz.addEventListener(ev,e=>{e.preventDefault();dz.classList.add("over")}));
  ["dragleave","drop"].forEach(ev=>dz.addEventListener(ev,e=>{e.preventDefault();dz.classList.remove("over")}));
  dz.addEventListener("drop", e=>{
    const f = e.dataTransfer.files[0]; if(!f) return;
    const r = new FileReader();
    r.onload = () => target.value = r.result;
    r.readAsText(f);
  });
});

// Render helpers
function setGauge(id, score){
  const el = document.getElementById(id);
  const bar = el.querySelector(".bar");
  const val = el.querySelector(".gauge-value");
  const C = 2*Math.PI*50;
  bar.style.strokeDashoffset = C - (C*score/100);
  // color
  let color = "var(--accent)";
  if(score>=70) color = "var(--danger)";
  else if(score>=40) color = "var(--warn)";
  bar.style.stroke = color;
  val.firstChild.nodeValue = score;
}
function renderMetrics(id, metrics){
  const el = document.getElementById(id);
  el.innerHTML = "";
  for(const k in metrics){
    const c = document.createElement("div");
    c.className = "chip";
    c.innerHTML = `<span class="k">${k}</span><span class="v">${metrics[k]}</span>`;
    el.appendChild(c);
  }
}

// Run handlers
document.getElementById("run-doc").addEventListener("click",async()=>{
  const a = document.getElementById("docA").value;
  const b = document.getElementById("docB").value;
  if(!a||!b){alert("Please enter text in both fields");return;}
  const formData = new FormData();
  formData.append('detection_type', 'document');
  formData.append('file1_content', a);
  formData.append('file2_content', b);
  formData.append('file1_name', 'docA');
  formData.append('file2_name', 'docB');
  try{
    const response = await fetch('/detect', {method:'POST', body: formData});
    const data = await response.json();
    if(data.success){
      const score = parseFloat(data.result);
      setGauge("gauge-doc", score);
      renderMetrics("metrics-doc", data.metrics || {"Similarity": data.result});
    }else{
      alert("Error: "+data.error);
    }
  }catch(e){
    console.error(e);
    const r = Veritas.detectDocument(a,b);
    setGauge("gauge-doc", r.score);
    renderMetrics("metrics-doc", r.metrics);
  }
});
document.getElementById("run-code").addEventListener("click",async()=>{
  const a = document.getElementById("codeA").value;
  const b = document.getElementById("codeB").value;
  if(!a||!b){alert("Please enter code in both fields");return;}
  const formData = new FormData();
  formData.append('detection_type', 'code');
  formData.append('file1_content', a);
  formData.append('file2_content', b);
  formData.append('file1_name', 'codeA');
  formData.append('file2_name', 'codeB');
  try{
    const response = await fetch('/detect', {method:'POST', body: formData});
    const data = await response.json();
    if(data.success){
      const score = parseFloat(data.result);
      setGauge("gauge-code", score);
      renderMetrics("metrics-code", {"Similarity": data.result});
    }else{
      alert("Error: "+data.error);
    }
  }catch(e){
    console.error(e);
    const r = Veritas.detectCode(a,b);
    setGauge("gauge-code", r.score);
    renderMetrics("metrics-code", r.metrics);
  }
});
document.getElementById("run-ai").addEventListener("click",()=>{
  const t = document.getElementById("aiText").value;
  const r = Veritas.detectAI(t);
  setGauge("gauge-ai", r.score);
  renderMetrics("metrics-ai", r.metrics);
});
