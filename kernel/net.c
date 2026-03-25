#include "types.h"
#include "param.h"
#include "memlayout.h"
#include "riscv.h"
#include "spinlock.h"
#include "proc.h"
#include "defs.h"
#include "fs.h"
#include "sleeplock.h"
#include "file.h"
#include "net.h"

// xv6's ethernet and IP addresses
static uint8 local_mac[ETHADDR_LEN] = { 0x52, 0x54, 0x00, 0x12, 0x34, 0x56 };
static uint32 local_ip = MAKE_IP_ADDR(10, 0, 2, 15);

// qemu host's ethernet address.
static uint8 host_mac[ETHADDR_LEN] = { 0x52, 0x55, 0x0a, 0x00, 0x02, 0x02 };

static struct spinlock netlock;
//MODDED
struct sock{
  struct spinlock lk;
  int used;
  uint16 port;
  char* rxq[MAXPKT];
  int head;
  int tail;
}sockets [NSOCK];

void
netinit(void)
{
  initlock(&netlock, "netlock");
  for(int i = 0; i < NSOCK; i++){
    initlock(&sockets[i].lk, "sock");
    sockets[i].used = 0;
  }
}


//
// bind(int port)
// prepare to receive UDP packets address to the port,
// i.e. allocate any queues &c needed.
//
uint64
sys_bind(void)
{
  int port;
  argint(0,&port);
  acquire(&netlock);
  for(int i = 0; i < NSOCK; i++){
    if(sockets[i].used == 0){
      sockets[i].used = 1;
      sockets[i].port = port;
      sockets[i].head = 0;
      sockets[i].tail = 0;
      release(&netlock);
      return 0;
    }
  }
  release(&netlock);

  return -1;
}

//
// unbind(int port)
// release any resources previously created by bind(port);
// from now on UDP packets addressed to port should be dropped.
//
uint64
sys_unbind(void)
{
  //
  // Optional: Your code here.
  //

  return 0;
}

//
// recv(int dport, int *src, short *sport, char *buf, int maxlen)
// if there's a received UDP packet already queued that was
// addressed to dport, then return it.
// otherwise wait for such a packet.
//
// sets *src to the IP source address.
// sets *sport to the UDP source port.
// copies up to maxlen bytes of UDP payload to buf.
// returns the number of bytes copied,
// and -1 if there was an error.
//
// dport, *src, and *sport are host byte order.
// bind(dport) must previously have been called.
//
uint64
sys_recv(void)
{
  //
  // Your code here.
  //
  int dport;
  argint(0, &dport);
  uint64 srcaddr, sportaddr, bufaddr;
  argaddr(1, &srcaddr);
  argaddr(2, &sportaddr);
  argaddr(3, &bufaddr);
  int maxlen;
  argint(4, &maxlen);
  
  acquire(&netlock);
  struct sock *s = 0;
  for(int i = 0; i < NSOCK; i++)
    if(sockets[i].used && sockets[i].port == dport){
      s = &sockets[i]; break;
    }
  release(&netlock);
  if(!s) return -1;
  acquire(&s->lk);
  //if no data available, sleep for data
  while(s->head == s->tail){
    //we should always be careful to deal with a sleeping "dead" proc
    if(myproc()->killed){
      release(&s->lk); return -1;
    }
    sleep(&s->rxq, &s->lk);
  }
  //get the buf and let ptr go
  char* buf = s->rxq[s->head];
  s->head = (s->head + 1) % MAXPKT;
  release(&s->lk);

  struct eth* eth = (struct eth*)buf;
  struct ip* ip = (struct ip*)(eth + 1);
  struct udp* udp = (struct udp*)(ip + 1);
  uint32 src = ntohl(ip->ip_src);
  uint16 sport = ntohs(udp->sport);
  int reallen = ntohs(udp->ulen) - sizeof(struct udp);

  struct proc *p = myproc();
  if(copyout(p->pagetable, srcaddr, (char *)&src, sizeof(src)) < 0 || copyout(p->pagetable, sportaddr, (char *)&sport, sizeof(sport)) < 0){
    kfree(buf); return -1;
  }

  int copylen = reallen > maxlen ? maxlen : reallen;
  char *payload = (char *)(udp + 1);
  
  if(copyout(p->pagetable, bufaddr, payload, copylen) < 0){
    kfree(buf); return -1;
  }

  kfree(buf); return copylen;
}

// This code is lifted from FreeBSD's ping.c, and is copyright by the Regents
// of the University of California.
static unsigned short
in_cksum(const unsigned char *addr, int len)
{
  int nleft = len;
  const unsigned short *w = (const unsigned short *)addr;
  unsigned int sum = 0;
  unsigned short answer = 0;

  /*
   * Our algorithm is simple, using a 32 bit accumulator (sum), we add
   * sequential 16 bit words to it, and at the end, fold back all the
   * carry bits from the top 16 bits into the lower 16 bits.
   */
  while (nleft > 1)  {
    sum += *w++;
    nleft -= 2;
  }

  /* mop up an odd byte, if necessary */
  if (nleft == 1) {
    *(unsigned char *)(&answer) = *(const unsigned char *)w;
    sum += answer;
  }

  /* add back carry outs from top 16 bits to low 16 bits */
  sum = (sum & 0xffff) + (sum >> 16);
  sum += (sum >> 16);
  /* guaranteed now that the lower 16 bits of sum are correct */

  answer = ~sum; /* truncate to 16 bits */
  return answer;
}

//
// send(int sport, int dst, int dport, char *buf, int len)
//
uint64
sys_send(void)
{
  struct proc *p = myproc();
  int sport;
  int dst;
  int dport;
  uint64 bufaddr;
  int len;

  argint(0, &sport);
  argint(1, &dst);
  argint(2, &dport);
  argaddr(3, &bufaddr);
  argint(4, &len);

  int total = len + sizeof(struct eth) + sizeof(struct ip) + sizeof(struct udp);
  if(total > PGSIZE)
    return -1;

  char *buf = kalloc();
  if(buf == 0){
    printf("sys_send: kalloc failed\n");
    return -1;
  }
  memset(buf, 0, PGSIZE);

  struct eth *eth = (struct eth *) buf;
  memmove(eth->dhost, host_mac, ETHADDR_LEN);
  memmove(eth->shost, local_mac, ETHADDR_LEN);
  eth->type = htons(ETHTYPE_IP);

  struct ip *ip = (struct ip *)(eth + 1);
  ip->ip_vhl = 0x45; // version 4, header length 4*5
  ip->ip_tos = 0;
  ip->ip_len = htons(sizeof(struct ip) + sizeof(struct udp) + len);
  ip->ip_id = 0;
  ip->ip_off = 0;
  ip->ip_ttl = 100;
  ip->ip_p = IPPROTO_UDP;
  ip->ip_src = htonl(local_ip);
  ip->ip_dst = htonl(dst);
  ip->ip_sum = in_cksum((unsigned char *)ip, sizeof(*ip));

  struct udp *udp = (struct udp *)(ip + 1);
  udp->sport = htons(sport);
  udp->dport = htons(dport);
  udp->ulen = htons(len + sizeof(struct udp));

  char *payload = (char *)(udp + 1);
  if(copyin(p->pagetable, payload, bufaddr, len) < 0){
    kfree(buf);
    printf("send: copyin failed\n");
    return -1;
  }

  if(e1000_transmit(buf, total) < 0) {
    kfree(buf);
    return 0;
  }

  return 0;
}

void
ip_rx(char *buf, int len)
{
  // don't delete this printf; make grade depends on it.
  static int seen_ip = 0;
  if(seen_ip == 0)
    printf("ip_rx: received an IP packet\n");
  seen_ip = 1;

  //
  // Your code here.
  //
  
  //if we start with 0x1000, it looks like
  //0x1000: ethhead 14
  //0x100E: iphead  20
  //0x1022: udphead 8
  //0x102A: realdata
  //the higher lvl func net_rx has checked the eth head
  //and sent it here so no need to read eth again
  struct eth* eth = (struct eth*)buf;
  struct ip* ip = (struct ip*)(eth + 1);
  //check if it is actually a udp
  if(ip->ip_p != IPPROTO_UDP){
    kfree(buf);
    return;
  }
  struct udp* udp = (struct udp*)(ip + 1);
  //here we use Net To Host Short macro
  //in net.h to change big endian to little endian
  uint16 dport = ntohs(udp->dport);
  acquire(&netlock);
  struct sock* s = 0;
  for(int i = 0; i < NSOCK; i++)
    if(sockets[i].used && sockets[i].port == dport){
      s = &sockets[i]; break;
    }
  release(&netlock);
  //if cant find just throw it away
  if(!s) {kfree(buf); return;}

  acquire(&s->lk);
  int nxttail = (s->tail + 1) % MAXPKT;
  if(nxttail == s->head){ //full
    release(&s->lk);
    kfree(buf); return;
  }
  //we use a brand new buf pointer to overwrite it
  //so in sys_recv, if we hope to read a buf
  //we just copy its addr without concerning it will be kfreed here
  //if we are sure that we'll put the received data into the rx queue, 
  //we yield the power of kfree to sys_recv
  s->rxq[s->tail] = buf;
  s->tail = nxttail;
  //let the process to read
  wakeup(&s->rxq);
  release(&s->lk);
}

//
// send an ARP reply packet to tell qemu to map
// xv6's ip address to its ethernet address.
// this is the bare minimum needed to persuade
// qemu to send IP packets to xv6; the real ARP
// protocol is more complex.
//
void
arp_rx(char *inbuf)
{
  static int seen_arp = 0;

  if(seen_arp){
    kfree(inbuf);
    return;
  }
  printf("arp_rx: received an ARP packet\n");
  seen_arp = 1;

  struct eth *ineth = (struct eth *) inbuf;
  struct arp *inarp = (struct arp *) (ineth + 1);

  char *buf = kalloc();
  if(buf == 0)
    panic("send_arp_reply");
  
  struct eth *eth = (struct eth *) buf;
  memmove(eth->dhost, ineth->shost, ETHADDR_LEN); // ethernet destination = query source
  memmove(eth->shost, local_mac, ETHADDR_LEN); // ethernet source = xv6's ethernet address
  eth->type = htons(ETHTYPE_ARP);

  struct arp *arp = (struct arp *)(eth + 1);
  arp->hrd = htons(ARP_HRD_ETHER);
  arp->pro = htons(ETHTYPE_IP);
  arp->hln = ETHADDR_LEN;
  arp->pln = sizeof(uint32);
  arp->op = htons(ARP_OP_REPLY);

  memmove(arp->sha, local_mac, ETHADDR_LEN);
  arp->sip = htonl(local_ip);
  memmove(arp->tha, ineth->shost, ETHADDR_LEN);
  arp->tip = inarp->sip;

  e1000_transmit(buf, sizeof(*eth) + sizeof(*arp));

  kfree(inbuf);
}

void
net_rx(char *buf, int len)
{
  struct eth *eth = (struct eth *) buf;

  if(len >= sizeof(struct eth) + sizeof(struct arp) &&
     ntohs(eth->type) == ETHTYPE_ARP){
    arp_rx(buf);
  } else if(len >= sizeof(struct eth) + sizeof(struct ip) &&
     ntohs(eth->type) == ETHTYPE_IP){
    ip_rx(buf, len);
  } else {
    kfree(buf);
  }
}
