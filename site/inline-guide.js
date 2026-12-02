import {getLanguage,t,setMessage} from './i18n.js?v=20261202grid1';
const track=document.querySelector('#guide-pages');
const picker=document.querySelector('#guide-chapter');
const previous=document.querySelector('#guide-prev'),next=document.querySelector('#guide-next');
let pages={},index=0,timer;
const el=(tag,html)=>{const e=document.createElement(tag);if(html!==undefined)e.innerHTML=html;return e;};
function update(){
 previous.disabled=index===0;next.disabled=index===track.children.length-1;picker.value=index;
 setMessage(document.querySelector('#guide-position'),'{page} / {total}',{page:index+1,total:track.children.length});
 for(const [i,article] of [...track.children].entries())article.inert=i!==index;
 // All text stays readable at its natural size. Match the rail to the current chapter.
 const article=track.children[index];if(article)track.style.height=`${article.offsetHeight+12}px`;
}
function go(i,smooth=true){index=Math.max(0,Math.min(track.children.length-1,i));update();track.scrollTo({left:track.children[index].offsetLeft-track.firstElementChild.offsetLeft,behavior:smooth&&!matchMedia('(prefers-reduced-motion: reduce)').matches?'smooth':'instant'});}
function render(){
 const chapters=pages[getLanguage()];if(!chapters)return;
 track.replaceChildren();picker.replaceChildren();
 chapters.forEach((p,i)=>{
  const a=el('article');a.className='guide-page';a.setAttribute('aria-label',`${i+1}. ${p.title}`);
  a.append(el('p',p.label),el('h3',p.title));a.firstChild.className='eyebrow';
  for(const b of p.blocks){const x=b.args;
   if(b.type==='text')a.append(el('p',x[0]));
   if(b.type==='heading')a.append(el('h4',x[0]));
   if(b.type==='note'){const n=el('aside',x[0]);n.className='guide-note';a.append(n);}
   if(b.type==='table'){const table=el('table');if(b.headers){const tr=el('tr');b.headers.forEach(s=>tr.append(el('th',s)));const head=el('thead');head.append(tr);table.append(head);}const body=el('tbody');for(const row of x[0]){const tr=el('tr');row.forEach(s=>tr.append(el('td',s)));body.append(tr);}table.append(body);a.append(table);}
   if(b.type==='screenshot'){const f=el('figure');const image=el('img');image.src=`guide-images/${x[0]}.png`;image.width=240;image.height=240;image.alt=x[1];image.loading='lazy';const caption=el('figcaption');caption.append(el('strong',x[1]),el('p',x[2]));f.append(image,caption);a.append(f);}
  }
  track.append(a);const option=el('option');option.value=i;option.textContent=`${String(i+1).padStart(2,'0')} · ${p.title}`;picker.append(option);
 });
 requestAnimationFrame(()=>go(index,false));
}
previous.onclick=()=>go(index-1);next.onclick=()=>go(index+1);picker.onchange=()=>go(+picker.value);
track.addEventListener('scroll',()=>{clearTimeout(timer);timer=setTimeout(()=>{if(!track.children.length)return;const start=track.firstElementChild.offsetLeft;let closest=0,dist=Infinity;[...track.children].forEach((p,i)=>{const d=Math.abs(p.offsetLeft-start-track.scrollLeft);if(d<dist){dist=d;closest=i;}});index=closest;update();},120);},{passive:true});
track.addEventListener('keydown',e=>{if(e.key==='ArrowLeft'||e.key==='ArrowRight'){e.preventDefault();go(index+(e.key==='ArrowRight'?1:-1));}});
// Native horizontal swipe/trackpad scrolling. Shift+wheel also moves the rail.
track.addEventListener('wheel',e=>{if(e.shiftKey&&Math.abs(e.deltaY)>Math.abs(e.deltaX)){e.preventDefault();track.scrollLeft+=e.deltaY;}},{passive:false});
new ResizeObserver(()=>{if(track.children.length)go(index,false);}).observe(track.parentElement);
document.addEventListener('chiptrack:language',render);
fetch(new URL('guide-content.json?v=20261202v1',import.meta.url)).then(r=>{if(!r.ok)throw Error(r.status);return r.json();}).then(data=>{pages=data;render();}).catch(()=>{track.textContent=t('Unable to load the guide. The PDF downloads are still available.');});
