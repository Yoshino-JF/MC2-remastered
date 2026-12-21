// One board per host. Addresses and ports exist only inside the virtual room.
export class Room {
  peers = new Map();
  serial = 0;
  join(id, send) {
    if (this.peers.has(id) || this.peers.size >= 10) return false;
    let n = 2;
    while ([...this.peers.values()].some(p => p.ip === '10.77.0.' + n)) n++;
    const peer = {id, send, ip:'10.77.0.' + n, sockets:new Map()};
    this.peers.set(id, peer);
    send({op:'hello',ip:peer.ip});
    return true;
  }
  close(peer, fd) {
    const sock = peer.sockets.get(fd);
    if (!sock) return;
    peer.sockets.delete(fd);
    if (sock.partner) {
      sock.partner.peer.send({op:'eof',fd:sock.partner.fd});
      sock.partner.partner = null;
    }
    if (sock.listen) for (const other of this.peers.values()) for (const s of other.sockets.values()) {
      if (s.pending?.listener === sock) {
        s.pending = null;
        other.send({op:'refused',fd:s.fd});
      }
    }
  }
  leave(id) {
    const peer = this.peers.get(id);
    if (!peer) return;
    for (const fd of peer.sockets.keys()) this.close(peer,fd);
    this.peers.delete(id);
  }
  route(id,m) {
    const peer=this.peers.get(id);
    if (!peer || !m || !Number.isInteger(m.fd) || m.fd<512 || m.fd>=1024) return;
    const fd=m.fd, port=m.port;
    const portOK=Number.isInteger(port) && port>0 && port<=65535;
    const s=peer.sockets.get(fd);
    if (m.op==='bind' && !s && portOK && [1,2].includes(m.type)) {
      peer.sockets.set(fd,{fd,peer,port,type:m.type}); return;
    }
    if (!s) return;
    if (m.op==='close') return this.close(peer,fd);
    if (m.op==='listen' && s.type===1) {s.listen=true;return;}
    const peers=[...this.peers.values()];
    if (m.op==='connect' && s.type===1 && !s.partner && !s.pending) {
      const dst=peers.find(p=>p.ip===m.ip);
      const listener=dst && [...dst.sockets.values()].find(d=>d.listen && d.port===port);
      if (!listener) return peer.send({op:'refused',fd});
      const token=String(++this.serial);
      s.pending={listener,token};
      return dst.send({op:'incoming',fd:listener.fd,token,ip:peer.ip,port:s.port});
    }
    if (m.op==='accept' && s.type===1 && !s.partner && !s.listen && typeof m.token==='string') {
      for (const client of peers) for (const c of client.sockets.values()) {
        if (c.pending?.token!==m.token || c.pending.listener.peer!==peer || c.pending.listener.port!==s.port) continue;
        c.pending=null; c.partner=s; s.partner=c;
        return client.send({op:'connected',fd:c.fd});
      }
    }
    if (m.op!=='data' || typeof m.data!=='string' || m.data.length>87344 ||
        m.data.length%4 || !/^[A-Za-z0-9+/]*={0,2}$/.test(m.data)) return;
    const deliver=dst=>dst.peer.send({op:'data',fd:dst.fd,ip:peer.ip,port:s.port,data:m.data});
    if (s.type===1) { if(s.partner) deliver(s.partner); return; }
    const broadcast=['255.255.255.255','10.77.0.255'].includes(m.ip);
    for (const dst of peers) {
      if (broadcast ? dst===peer : m.ip!==dst.ip) continue;
      for (const d of dst.sockets.values()) if(d.type===2 && d.port===port) deliver(d);
    }
  }
}
