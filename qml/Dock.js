.pragma library

function leaf(kind) {
    return {tabs:[kind],active:0}
}
function split(axis,ratio,a,b) {
    return {axis:axis,ratio:ratio,a:a,b:b}
}
function preset(index,kinds,wide) {
    const cells=kinds.map(leaf)
    if(index===0)return cells[0]
    if(index===1)return split("y",.50,cells[0],cells[1])
    if(index===2)return split("y",.54,cells[0],split("x",.625,cells[1],cells[2]))
    if(index===3)return split("y",.5,split("x",.5,cells[0],cells[1]),split("x",.5,cells[2],cells[3]))
    const columns=wide?3:2
    function row(i) {return columns===3?split("x",1/3,cells[i],split("x",.5,cells[i+1],cells[i+2])):split("x",.5,cells[i],cells[i+1])}
    return wide?split("y",.5,row(0),row(3)):split("y",1/3,row(0),split("y",.5,row(2),row(4)))
}
function sanitize(root,valid) {
    let count=0
    function read(node,depth) {
        if(!node || depth>10 || count>10)return null
        if(node.axis==="x"||node.axis==="y") {
            let a=read(node.a,depth+1),b=read(node.b,depth+1)
            if(!a||!b)return null
            return split(node.axis,Math.max(.1,Math.min(.9,Number(node.ratio)||.5)),a,b)
        }
        if(!Array.isArray(node.tabs))return null
        let tabs=node.tabs.filter(x=>valid.includes(x)).slice(0,12)
        if(!tabs.length)return null
        ++count
        return {tabs:tabs,active:Math.max(0,Math.min(tabs.length-1,Math.floor(Number(node.active)||0)))}
    }
    let out=read(root,0)
    return count<=10?out:null
}
function at(tree,path) {
    for(let i=0;i<path.length;i++)tree=tree[path.charAt(i)]
    return tree
}
function set(tree,path,node) {
    if(!path.length)return node
    at(tree,path.slice(0,-1))[path.slice(-1)]=node
    return tree
}
function remove(tree,path,which) {
    let cell=at(tree,path)
    if(cell.tabs.length>1) {
        cell.tabs.splice(which,1)
        if(which<cell.active)--cell.active
        cell.active=Math.min(cell.tabs.length-1,cell.active)
        return tree
    }
    if(path.length===0)return tree
    const p=path.slice(0,-1)
    return set(tree,p,at(tree,p)[path.slice(-1)==="a"?"b":"a"])
}
function insert(tree,path,cell,where) {
    const branch=at(tree,path)
    if(where==="tab") {
        branch.active=branch.tabs.length
        branch.tabs.push(cell.tabs[cell.active])
        return tree
    }
    const first=where==="left"||where==="top"
    const axis=where==="top"||where==="bottom"?"y":"x"
    return set(tree,path,split(axis,.5,first?cell:branch,first?branch:cell))
}
function exchange(tree,from,to,where) {
    const src=at(tree,from),dest=at(tree,to)
    if(where==="swap") {
        const old=src.tabs[src.active]
        src.tabs[src.active]=dest.tabs[dest.active]
        dest.tabs[dest.active]=old
        return tree
    }
    if(from===to) {
        if(src.tabs.length===1 || where==="tab")return tree
        const tab=leaf(src.tabs[src.active])
        tree=remove(tree,from,src.active)
        return insert(tree,to,tab,where)
    }
    tree=insert(tree,to,leaf(src.tabs[src.active]),where)
    return remove(tree,from,src.active)
}
function minimum(tree) {
    if(tree.tabs)return {w:212,h:tree.tabs.length>1?165:138}
    const a=minimum(tree.a),b=minimum(tree.b)
    return tree.axis==="x"?{w:a.w+b.w+6,h:Math.max(a.h,b.h)}:{w:Math.max(a.w,b.w),h:a.h+b.h+6}
}
function layout(tree,w,h) {
    let cells=[],bars=[]
    const gap=6
    function fill(node,path,x,y,width,height) {
        if(node.tabs) {
            cells.push({x:x,y:y,w:width,h:height,path:path,tabs:node.tabs,active:node.active,kind:node.tabs[node.active]})
            return
        }
        let hor=node.axis==="x"
        let span=Math.max(2,(hor?width:height)-gap)
        let a=minimum(node.a),b=minimum(node.b)
        let first=hor?a.w:a.h,second=hor?b.w:b.h
        const factor=Math.min(1.0,span/(first+second))
        let lo=first*factor,hi=span-second*factor
        let cut=Math.round(Math.max(lo,Math.min(hi,node.ratio*span)))
        bars.push({x:hor?x+cut:x,y:hor?y:y+cut,w:hor?gap:width,h:hor?height:gap,
                   axis:node.axis,path:path,base:hor?x:y,span:span,lo:lo,hi:hi})
        fill(node.a,path+"a",x,y,hor?cut:width,hor?height:cut)
        fill(node.b,path+"b",hor?x+cut+gap:x,hor?y:y+cut+gap,hor?span-cut:width,hor?height:span-cut)
    }
    fill(tree,"",0,0,Math.round(w),Math.round(h))
    return {cells:cells,bars:bars}
}
function target(cell,p) {
    const x=p.x/cell.w,y=p.y/cell.h
    if(p.y<32)return "swap"
    if(x<.24)return "left"
    if(x>.76)return "right"
    if(y<.32)return "top"
    if(y>.74)return "bottom"
    return "tab"
}
