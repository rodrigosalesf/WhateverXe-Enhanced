import {readFile,writeFile,rename} from "node:fs/promises";
import {resolve} from "node:path";
import {fileURLToPath} from "node:url";
const source="https://api.github.com/repos/rodrigosalesf/WhateverXe-Enhanced/contents/docs/research?ref=docs%2Fintel-macos-driver-research";
export function normalize(rows){
 if(!Array.isArray(rows)) throw Error("Expected directory listing");
 const seen=new Set();
 return rows.filter(x=>x.type==="file").map(x=>{
  if(typeof x.name!=="string"||!/^[A-Za-z0-9._-]+\.md$/.test(x.name)||x.path!=="docs/research/"+x.name||! /^[0-9a-f]{40}$/.test(x.sha)||!Number.isSafeInteger(x.size)||x.size<0||seen.has(x.path))throw Error("Invalid or duplicate archive record");
  seen.add(x.path);
  return {name:x.name,path:x.path,sha:x.sha,size:x.size,url:"https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/docs/intel-macos-driver-research/"+x.path};
 }).sort((a,b)=>a.path.localeCompare(b.path));
}
export function diff(before,after){
 const prev=new Map(before.map(x=>[x.path,x.sha])),next=new Map(after.map(x=>[x.path,x.sha]));
 return {added:after.filter(x=>!prev.has(x.path)).map(x=>x.path),changed:after.filter(x=>prev.has(x.path)&&prev.get(x.path)!==x.sha).map(x=>x.path),removed:before.filter(x=>!next.has(x.path)).map(x=>x.path)};
}
async function main(){
 const file=resolve(process.argv[2]||fileURLToPath(new URL("./archive-inventory.json",import.meta.url)));
 const before=JSON.parse(await readFile(file,"utf8"));
 const headers={"accept":"application/vnd.github+json","user-agent":"AEKB-collector/0.1"};
 if(process.env.GITHUB_TOKEN)headers.authorization="Bearer "+process.env.GITHUB_TOKEN;
 const r=await fetch(source,{headers,redirect:"error",signal:AbortSignal.timeout(15000)});
 if(!r.ok)throw Error("GitHub HTTP "+r.status);
 const records=normalize(await r.json());
 const changes=diff(before.records,records);
 if(Object.values(changes).some(v=>v.length)){
  const tmp=file+".tmp";await writeFile(tmp,JSON.stringify({version:1,source,retrieved_on:new Date().toISOString().slice(0,10),records},null,2)+"\n");await rename(tmp,file);
 }
 console.log(JSON.stringify({count:records.length,...changes},null,2));
}
if(process.argv[1]&&resolve(process.argv[1])===fileURLToPath(import.meta.url))main().catch(e=>{console.error(e.message);process.exitCode=1});
