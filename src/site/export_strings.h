// Generated from WebMaker 98 1.x (webmaker98/export.py): the exported pages' CSS and scripts.
// Keep byte-for-byte the same so 2.0 writes the same sites.
#pragma once
#include <map>
#include <string>
namespace wm::exportstr {
inline const char* const CSS = R"WM(
body { margin: 0; padding: 0; }
.wm-page { position: relative; margin: 0 auto; text-align: left; }
.wm-el { position: absolute; overflow: hidden; box-sizing: border-box; }
.wm-flex { display: flex; align-items: center; width: 100%; height: 100%; }
.wm-el img { display: block; }
.wm-blink { animation: wm-blink 1s step-start infinite; }
@keyframes wm-blink { 50% { visibility: hidden; } }
.wm-btn { display: flex; align-items: center; justify-content: center; width: 100%; height: 100%;
  box-sizing: border-box; text-decoration: none; background: #c0c0c0; color: #000;
  border: 2px solid; border-color: #fff #404040 #404040 #fff; }
.wm-btn:active { border-color: #404040 #fff #fff #404040; }
.wm-btn3d { display: flex; align-items: center; justify-content: center; width: 100%; height: 100%;
  box-sizing: border-box; text-decoration: none; color: #fff; border: 3px outset #6688ff;
  background: linear-gradient(#99bbff, #2244aa); text-shadow: 1px 1px 0 #000; }
.wm-btn3d:hover { background: linear-gradient(#bbddff, #3366dd); }
.wm-btn3d:active { border-style: inset; }
.wm-neon { display: flex; align-items: center; justify-content: center; width: 100%; height: 100%;
  box-sizing: border-box; text-decoration: none; border: 2px solid currentColor; border-radius: 6px;
  background: #000; }
.wm-neon:hover { background: #222; }
a.wm-text:hover { color: #ff0000 !important; }
.wm-nav { display: flex; width: 100%; height: 100%; gap: 4px; }
.wm-nav > * { flex: 1; }
.wm-blog-post { display: flex; align-items: flex-start; gap: 8px; }
.wm-blog-post img { flex: none; }
.wm-blog-date { font-weight: normal; font-style: normal; opacity: 0.85; }
.wm-blog-ex { font-weight: normal; font-style: normal; margin-top: 2px; }
.wm-win { width: 100%; height: 100%; box-sizing: border-box; background: #c0c0c0; padding: 2px;
  border: 2px solid; border-color: #dfdfdf #000 #000 #dfdfdf; box-shadow: inset 1px 1px #fff, inset -1px -1px #808080;
  display: flex; flex-direction: column; }
.wm-win-title { height: 18px; flex: none; display: flex; align-items: center; justify-content: space-between;
  padding: 0 2px 0 4px; color: #fff; font: bold 12px Tahoma, Verdana, "DejaVu Sans", sans-serif;
  user-select: none; white-space: nowrap; overflow: hidden; }
.wm-win-btns { display: flex; gap: 2px; }
.wm-win-btns b { display: block; width: 16px; height: 14px; box-sizing: border-box; background: #c0c0c0; color: #000;
  border: 1px solid; border-color: #fff #000 #000 #fff; font: bold 10px/12px Verdana, sans-serif; text-align: center; }
.wm-win-btns b:active { border-color: #000 #fff #fff #000; }
.wm-win-body { flex: 1; margin-top: 2px; padding: 6px; overflow: auto; box-sizing: border-box;
  border: 2px solid; border-color: #808080 #fff #fff #808080; }
.wm-list { margin: 0; padding: 0; list-style: none; }
.wm-list li { display: flex; align-items: center; gap: 8px; }
.wm-gallery { position: relative; width: 100%; height: 100%; }
.wm-gallery a { position: absolute; display: block; box-sizing: border-box; }
.wm-gallery img { width: 100%; height: 100%; }
)WM";
inline const char* const COUNTER_JS = R"WM(
(function(){var cs=document.querySelectorAll('.wm-counter');
for(var i=0;i<cs.length;i++)(function(c){var key=c.getAttribute('data-key'),once=c.getAttribute('data-once')=='1',
seen=false;try{seen=localStorage.getItem('wm98-seen-'+key)=='1';}catch(e){}
var op=(@PREVIEW@||(once&&seen))?'get':'hit',x=new XMLHttpRequest();
x.open('GET','@SERVICE@/'+op+'/@NS@/'+key,true);
x.onload=function(){if(x.status!=200)return;var v;try{v=JSON.parse(x.responseText).value;}catch(e){return;}
if(typeof v!='number')return;if(op=='hit'&&once){try{localStorage.setItem('wm98-seen-'+key,'1');}catch(e){}}
var n=String(parseInt(c.getAttribute('data-start'),10)+v),d=parseInt(c.getAttribute('data-digits'),10),
imgs=c.getAttribute('data-imgs').split('|');while(n.length<d)n='0'+n;
var h='';for(var j=0;j<n.length;j++)h+='<img src="'+imgs[+n.charAt(j)]+'" alt="'+n.charAt(j)+'">';
c.innerHTML=h;c.title=n+' visits';};x.send();})(cs[i]);})();)WM";
inline const std::map<std::string, std::string>& widgetJs() {
    static const std::map<std::string, std::string> m = {
        {"window", R"WM(
(function(){var ws=document.querySelectorAll('.wm-win[data-drag]');for(var i=0;i<ws.length;i++)(function(w){
var el=w.parentNode,t=w.querySelector('.wm-win-title'),body=w.querySelector('.wm-win-body'),h0=el.style.height;
t.style.cursor='move';t.addEventListener('pointerdown',function(e){if(e.target.tagName=='B')return;e.preventDefault();
var sx=e.clientX-el.offsetLeft,sy=e.clientY-el.offsetTop;window.wmZ=(window.wmZ||100)+1;el.style.zIndex=window.wmZ;
function mv(e){el.style.left=(e.clientX-sx)+'px';el.style.top=(e.clientY-sy)+'px';}
function up(){document.removeEventListener('pointermove',mv);document.removeEventListener('pointerup',up);}
document.addEventListener('pointermove',mv);document.addEventListener('pointerup',up);});
var b=w.querySelectorAll('.wm-win-btns b');if(b.length==3){
b[0].onclick=function(){body.style.display='none';el.style.height=(t.offsetHeight+10)+'px';};
b[1].onclick=function(){body.style.display='';el.style.height=h0;};
b[2].onclick=function(){el.style.display='none';};}})(ws[i]);})();)WM"},
        {"countdown", R"WM(
(function(){var cs=document.querySelectorAll('.wm-countdown');for(var i=0;i<cs.length;i++)(function(c){
var p=c.getAttribute('data-date').split('-'),target=new Date(+p[0],p[1]-1,+p[2]),
time=c.getAttribute('data-show')=='days + time',imgs=c.getAttribute('data-imgs'),
b=c.querySelector('.wm-cd-b'),n=c.querySelector('.wm-cd-n'),a=c.querySelector('.wm-cd-a'),tm=null;
function two(v){return(v<10?'0':'')+v;}
function draw(){var now=new Date(),today=new Date(now.getFullYear(),now.getMonth(),now.getDate()),
days=Math.round((target-today)/864e5);
if(days<=0){b.textContent='';n.textContent='';a.textContent=c.getAttribute('data-done');if(tm)clearInterval(tm);return;}
if(time){var ms=target-now;n.textContent=Math.floor(ms/864e5)+'d '+two(Math.floor(ms/36e5)%24)+'h '+
two(Math.floor(ms/6e4)%60)+'m '+two(Math.floor(ms/1e3)%60)+'s';return;}
if(imgs){var im=imgs.split('|'),s=String(days),h='';for(var j=0;j<s.length;j++)h+='<img src="'+im[+s.charAt(j)]+'" alt="'+
s.charAt(j)+'">';n.innerHTML=h;}else n.textContent=days;
a.textContent=c.getAttribute(days==1?'data-after1':'data-after');}
draw();if(time)tm=setInterval(draw,1000);})(cs[i]);})();)WM"},
        {"gallery", R"WM(
(function(){var as=document.querySelectorAll('.wm-gallery a');for(var i=0;i<as.length;i++)as[i].onclick=function(e){
e.preventDefault();var o=document.createElement('div');o.title='Click to close';
o.style.cssText='position:fixed;left:0;top:0;right:0;bottom:0;background:rgba(0,0,0,.85);z-index:10000;'+
'display:flex;align-items:center;justify-content:center;cursor:pointer';var im=document.createElement('img');
im.src=this.href;im.style.cssText='max-width:92%;max-height:92%;border:4px ridge #c0c0c0;background:#fff';
o.appendChild(im);o.onclick=function(){document.body.removeChild(o);};document.body.appendChild(o);};})();)WM"},
    };
    return m;
}
inline const std::map<std::string, std::string>& effectJs() {
    static const std::map<std::string, std::string> m = {
        {"sparkle trail", R"WM(
(function(){var c=['#ffff00','#ff00ff','#00ffff','#ffffff','#ff8800'],n=0;
document.addEventListener('mousemove',function(e){if(n++%2)return;var s=document.createElement('div');
s.textContent='\u2726';s.style.cssText='position:absolute;pointer-events:none;z-index:9999;left:'+(e.pageX-6)+
'px;top:'+(e.pageY-6)+'px;font-size:'+(8+Math.random()*12)+'px;color:'+c[Math.floor(Math.random()*c.length)]+
';transition:all .9s linear;';document.body.appendChild(s);
setTimeout(function(){s.style.top=(e.pageY+30)+'px';s.style.opacity=0;},20);
setTimeout(function(){s.parentNode.removeChild(s);},950);});})();)WM"},
        {"falling snow", R"WM(
(function(){var f=[],W=window.innerWidth,H=window.innerHeight;for(var i=0;i<40;i++){var s=document.createElement('div');
s.textContent=Math.random()<.5?'*':'\u2744';s.style.cssText='position:fixed;pointer-events:none;z-index:9998;color:#fff;'+
'font-size:'+(10+Math.random()*14)+'px;text-shadow:0 0 2px #88f';document.body.appendChild(s);
f.push({e:s,x:Math.random()*W,y:Math.random()*H,v:.5+Math.random()*1.5,p:Math.random()*6});}
setInterval(function(){W=window.innerWidth;H=window.innerHeight;f.forEach(function(o){o.y+=o.v;o.p+=.03;
if(o.y>H)o.y=-20;o.e.style.top=o.y+'px';o.e.style.left=(o.x+Math.sin(o.p)*20)+'px';});},30);})();)WM"},
        {"falling stars", R"WM(
(function(){var f=[],W=window.innerWidth,H=window.innerHeight,c=['#ff0','#f0f','#0ff','#fff'];for(var i=0;i<25;i++){
var s=document.createElement('div');s.textContent='\u2605';s.style.cssText='position:fixed;pointer-events:none;'+
'z-index:9998;font-size:'+(10+Math.random()*16)+'px;color:'+c[i%4];document.body.appendChild(s);
f.push({e:s,x:Math.random()*W,y:Math.random()*H,v:1+Math.random()*2});}
setInterval(function(){H=window.innerHeight;f.forEach(function(o){o.y+=o.v;if(o.y>H){o.y=-20;
o.x=Math.random()*window.innerWidth;}o.e.style.top=o.y+'px';o.e.style.left=o.x+'px';});},30);})();)WM"},
        {"sparkles + snow", R"WM(
(function(){var c=['#ffff00','#ff00ff','#00ffff','#ffffff','#ff8800'],n=0;
document.addEventListener('mousemove',function(e){if(n++%2)return;var s=document.createElement('div');
s.textContent='\u2726';s.style.cssText='position:absolute;pointer-events:none;z-index:9999;left:'+(e.pageX-6)+
'px;top:'+(e.pageY-6)+'px;font-size:'+(8+Math.random()*12)+'px;color:'+c[Math.floor(Math.random()*c.length)]+
';transition:all .9s linear;';document.body.appendChild(s);
setTimeout(function(){s.style.top=(e.pageY+30)+'px';s.style.opacity=0;},20);
setTimeout(function(){s.parentNode.removeChild(s);},950);});})();
(function(){var f=[],W=window.innerWidth,H=window.innerHeight;for(var i=0;i<40;i++){var s=document.createElement('div');
s.textContent=Math.random()<.5?'*':'\u2744';s.style.cssText='position:fixed;pointer-events:none;z-index:9998;color:#fff;'+
'font-size:'+(10+Math.random()*14)+'px;text-shadow:0 0 2px #88f';document.body.appendChild(s);
f.push({e:s,x:Math.random()*W,y:Math.random()*H,v:.5+Math.random()*1.5,p:Math.random()*6});}
setInterval(function(){W=window.innerWidth;H=window.innerHeight;f.forEach(function(o){o.y+=o.v;o.p+=.03;
if(o.y>H)o.y=-20;o.e.style.top=o.y+'px';o.e.style.left=(o.x+Math.sin(o.p)*20)+'px';});},30);})();)WM"},
    };
    return m;
}
}  // namespace wm::exportstr
