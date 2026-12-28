"use strict";
const assert = require("node:assert/strict");

// Independently recover the host camera's world projection from detached public
// geometry. This does not call the production preview-framing implementation.
function worldProjection(shapes,camera){
 const visible=shapes.filter(s=>s.visible!==false&&(s.triangles?.length??s.vertexCount)),lo=[Infinity,Infinity,Infinity],hi=[-Infinity,-Infinity,-Infinity];
 for(const shape of visible)for(let i=0;i<shape.vertices.length;i+=3)for(let j=0;j<3;j++){lo[j]=Math.min(lo[j],shape.vertices[i+j]);hi[j]=Math.max(hi[j],shape.vertices[i+j]);}
 const centre=lo.map((n,i)=>(n+hi[i])/2),y=camera.yaw*Math.PI/180,p=camera.pitch*Math.PI/180,right=[-Math.cos(y),Math.sin(y),0],up=[-Math.sin(y)*Math.sin(p),-Math.cos(y)*Math.sin(p),Math.cos(p)];
 const dot=(a,b)=>a.reduce((s,n,i)=>s+n*b[i],0);let span=0;
 for(const shape of visible)for(let i=0;i<shape.vertices.length;i+=3){const v=shape.vertices.slice(i,i+3).map((n,j)=>n-centre[j]);span=Math.max(span,Math.abs(dot(v,right)),Math.abs(dot(v,up)));}
 assert.ok(span>0&&Number.isFinite(span));
 return {scale:camera.zoom/span,projectedOrigin:[dot(centre,right)-camera.pan[0],dot(centre,up)-camera.pan[1]],centre,halfSpan:span,yaw:camera.yaw,pitch:camera.pitch,zoom:camera.zoom,pan:camera.pan};
}
module.exports = worldProjection;
