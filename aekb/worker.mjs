const CATALOG=[
  {
    "id": "metal",
    "title": "Metal",
    "url": "https://developer.apple.com/documentation/metal/",
    "summary": "graphics gpu render compute command buffer indirect command buffer ICB pipeline state binary archive shader",
    "kind": "official",
    "rights": "reference-only",
    "sdk": "unknown",
    "arch": "unspecified"
  },
  {
    "id": "metal-features",
    "title": "Metal feature sets",
    "url": "https://developer.apple.com/metal/Metal-Feature-Set-Tables.pdf",
    "summary": "graphics gpu capability feature family limits hardware availability verify Intel versus Apple silicon",
    "kind": "official",
    "rights": "reference-only",
    "sdk": "unknown",
    "arch": "unspecified"
  },
  {
    "id": "videotoolbox",
    "title": "VideoToolbox",
    "url": "https://developer.apple.com/documentation/videotoolbox/",
    "summary": "video codec decoding encoding hardware acceleration H264 HEVC VP9 AV1 session pixel buffer",
    "kind": "official",
    "rights": "reference-only",
    "sdk": "unknown",
    "arch": "unspecified"
  },
  {
    "id": "iosurface",
    "title": "IOSurface",
    "url": "https://developer.apple.com/documentation/iosurface/",
    "summary": "shared surface allocation memory pixel buffer GPU interprocess",
    "kind": "official",
    "rights": "reference-only",
    "sdk": "unknown",
    "arch": "unspecified"
  },
  {
    "id": "corevideo",
    "title": "Core Video",
    "url": "https://developer.apple.com/documentation/corevideo/",
    "summary": "CVPixelBuffer texture cache NV12 P010 pipeline video",
    "kind": "official",
    "rights": "reference-only",
    "sdk": "unknown",
    "arch": "unspecified"
  },
  {
    "id": "quartzcore",
    "title": "QuartzCore",
    "url": "https://developer.apple.com/documentation/quartzcore/",
    "summary": "Core Animation CALayer composition animation presentation",
    "kind": "official",
    "rights": "reference-only",
    "sdk": "unknown",
    "arch": "unspecified"
  },
  {
    "id": "iokit",
    "title": "IOKit",
    "url": "https://developer.apple.com/documentation/iokit/",
    "summary": "device services registry hardware IOKit drivers",
    "kind": "official",
    "rights": "reference-only",
    "sdk": "unknown",
    "arch": "unspecified"
  },
  {
    "id": "driverkit",
    "title": "DriverKit",
    "url": "https://developer.apple.com/documentation/driverkit/",
    "summary": "userspace driver hardware service API",
    "kind": "official",
    "rights": "reference-only",
    "sdk": "unknown",
    "arch": "unspecified"
  },
  {
    "id": "xnu",
    "title": "XNU public source",
    "url": "https://github.com/apple-oss-distributions/xnu",
    "summary": "Darwin kernel Mach BSD x86_64 arm64 source",
    "kind": "official-oss",
    "rights": "reference-only",
    "sdk": "unknown",
    "arch": "x86_64,arm64"
  },
  {
    "id": "wwdc",
    "title": "WWDC videos",
    "url": "https://developer.apple.com/videos/",
    "summary": "sessions talks graphics metal developer conference",
    "kind": "official",
    "rights": "reference-only",
    "sdk": "unknown",
    "arch": "unspecified"
  },
  {
    "id": "swift",
    "title": "Swift documentation",
    "url": "https://www.swift.org/documentation/",
    "summary": "Swift language programming compiler documentation",
    "kind": "official",
    "rights": "reference-only",
    "sdk": "unknown",
    "arch": "unspecified"
  },
  {
    "id": "wex-archive",
    "title": "WhateverXe research archive",
    "url": "https://github.com/rodrigosalesf/WhateverXe-Enhanced/tree/docs/intel-macos-driver-research/docs/research",
    "summary": "ACC research source inventory Intel macOS driver historical archive",
    "kind": "project",
    "rights": "reference-only",
    "sdk": "unknown",
    "arch": "x86_64"
  }
];
function collect(entries){const ids=new Set(),urls=new Set(),out=[];for(const e of entries){if(!/^[a-z0-9-]{1,64}$/.test(e.id)||typeof e.title!=="string"||typeof e.summary!=="string"||e.rights!=="reference-only"||!["official","official-oss","project"].includes(e.kind))throw Error("invalid record");if(!/^https:\/\/(developer\.apple\.com|github\.com|www\.swift\.org)\/[A-Za-z0-9._/-]+$/.test(e.url))throw Error("invalid source");const url=e.url.replace(/\/$/,"");if(ids.has(e.id)||urls.has(url))throw Error("duplicate source");ids.add(e.id);urls.add(url);out.push({...e,url});}return out;}

function searchLex(entries,q,limit=5){const terms=[...new Set(q.toLowerCase().match(/[a-z0-9_]+/g)||[])];return entries.map(e=>({e,score:terms.reduce((s,t)=>s+(e.title.toLowerCase().includes(t)?3:0)+(e.summary.toLowerCase().includes(t)?1:0),0)})).filter(x=>x.score>0).sort((a,b)=>b.score-a.score||a.e.id.localeCompare(b.e.id)).slice(0,limit).map(x=>({...x.e,score:x.score}));}

async function retrieve(entries,env,q,limit){if(env.AI&&env.VECTORIZE){try{const emb=await env.AI.run("@cf/baai/bge-base-en-v1.5",{text:[q]});if(!Array.isArray(emb.data?.[0])||emb.data[0].length!==768)throw Error("embedding shape");const res=await env.VECTORIZE.query(emb.data[0],{topK:limit});const matches=res.matches.map(m=>{const e=entries.find(x=>x.id===m.id);return e&&m.score>=0.35?{...e,score:m.score}:null;}).filter(Boolean);if(matches.length)return {mode:"semantic",results:matches};}catch(e){return {mode:"lexical-fallback",results:searchLex(entries,q,limit)};}}return {mode:"lexical",results:searchLex(entries,q,limit)};}

async function reindex(entries,env){if(!env.AI||!env.VECTORIZE)throw Error("missing bindings");const response=await env.AI.run("@cf/baai/bge-base-en-v1.5",{text:entries.map(e=>e.title+" "+e.summary)});if(response.data?.length!==entries.length||response.data.some(v=>!Array.isArray(v)||v.length!==768||v.some(x=>!Number.isFinite(x))))throw Error("embedding shape");return env.VECTORIZE.upsert(entries.map((e,i)=>({id:e.id,values:response.data[i]})));}

const VERSION="0.1.0";
const DOCS=collect(CATALOG);
const descriptions=[
{name:"search_knowledge",description:"Retrieve source references and authored topic summaries. This is not proof of API availability or hardware compatibility.",inputSchema:{type:"object",properties:{query:{type:"string",minLength:1,maxLength:512},limit:{type:"integer",minimum:1,maximum:10}},required:["query"],additionalProperties:false}},
{name:"get_index_status",description:"Return catalog count and retrieval binding availability.",inputSchema:{type:"object",properties:{},additionalProperties:false}}];
function json(data,status=200){return Response.json(data,{status,headers:{"cache-control":"no-store","x-content-type-options":"nosniff"}});}
async function authorized(req,env){if(typeof env.MCP_TOKEN!=="string"||env.MCP_TOKEN.length<32)return false;const supplied=req.headers.get("authorization")||"";if(supplied.length>1024)return false;const enc=new TextEncoder();const [a,b]=await Promise.all([supplied,"Bearer "+env.MCP_TOKEN].map(x=>crypto.subtle.digest("SHA-256",enc.encode(x))));const x=new Uint8Array(a),y=new Uint8Array(b);let diff=0;for(let i=0;i<x.length;i++)diff|=x[i]^y[i];return diff===0;}
export default {async fetch(req,env){
 const url=new URL(req.url);
 if(url.pathname==="/health"&&req.method==="GET")return json({service:"aekb",version:VERSION,catalog:DOCS.length});
 if(!["/mcp","/admin/reindex"].includes(url.pathname))return json({error:"not_found"},404);
 if(req.headers.has("origin"))return json({error:"origin_not_allowed"},403);
 if(!await authorized(req,url.pathname==="/admin/reindex"?{MCP_TOKEN:env.ADMIN_TOKEN}:env))return new Response("Unauthorized",{status:401,headers:{"www-authenticate":"Bearer","cache-control":"no-store"}});
 if(req.method!=="POST")return new Response("Method not allowed",{status:405,headers:{allow:"POST"}});
 if(url.pathname==="/admin/reindex"){try{return json({status:"submitted",mutation:await reindex(DOCS,env)});}catch{return json({error:"index_failed"},503);}}
 if(!req.headers.get("content-type")?.toLowerCase().startsWith("application/json"))return json({error:"unsupported_media_type"},415);
 const reader=req.body?.getReader();if(!reader)return json({error:"empty_body"},400);
 let chunks=[],size=0;while(true){const {done,value}=await reader.read();if(done)break;size+=value.length;if(size>16384){await reader.cancel();return json({error:"body_too_large"},413);}chunks.push(value);}
 const data=new Uint8Array(size);let offset=0;for(const c of chunks){data.set(c,offset);offset+=c.length;}
 let msg;try{msg=JSON.parse(new TextDecoder().decode(data));}catch{return json({jsonrpc:"2.0",id:null,error:{code:-32700,message:"Parse error"}},400);}
 const id=msg?.id??null;
 const respond=(result)=>json({jsonrpc:"2.0",id,result});
 const error=(code,message)=>json({jsonrpc:"2.0",id,error:{code,message}});
 if(!msg||Array.isArray(msg)||msg.jsonrpc!=="2.0"||typeof msg.method!=="string")return error(-32600,"Invalid Request");
 if(!Object.hasOwn(msg,"id"))return new Response(null,{status:202});
 if(msg.method==="initialize"){const versions=["2025-11-25","2025-06-18"];return respond({protocolVersion:versions.includes(msg.params?.protocolVersion)?msg.params.protocolVersion:versions[0],capabilities:{tools:{}},serverInfo:{name:"aekb",version:VERSION}});}
 if(msg.method==="ping")return respond({});
 if(msg.method==="tools/list")return respond({tools:descriptions});
 if(msg.method!=="tools/call")return error(-32601,"Method not found");
 const {name,arguments:args={}}=msg.params||{};
 let result;
 if(name==="get_index_status")result={catalog:DOCS.length,bindingsConfigured:!!(env.AI&&env.VECTORIZE),indexPopulation:"not verified"};
 else if(name==="search_knowledge"){const {query,limit=5}=args||{};if(typeof query!=="string"||!query.trim()||query.length>512||!Number.isInteger(limit)||limit<1||limit>10)return error(-32602,"Invalid arguments");result=await retrieve(DOCS,env,query,limit);}
 else return error(-32602,"Unknown tool");
 return respond({content:[{type:"text",text:JSON.stringify(result)}]});
}};

export {collect,searchLex,retrieve,reindex,DOCS};
