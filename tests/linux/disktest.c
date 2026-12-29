/* DISKTEST: the init of a minimal Linux that reads and writes the emulated IDE
 * disk (/dev/sda, O_DIRECT) and checks every sector; prints the time taken.
 * Not one of ctest's tests. Built like init.c (build.sh) with these kernel
 * options more: PCI ISA BLOCK SCSI BLK_DEV_SD ATA ATA_SFF ATA_BMDMA ATA_PIIX
 * PATA_LEGACY, and "nod /dev/sda 600 0 0 b 8 0" in initramfs.list (2.88 MB
 * floppy). The disk: 252000 sectors, each with its number in the first and the
 * last 4 bytes, mounted with "imgmount 2 disk.img -t hdd -fs none -size
 * 512,63,16,250 -ide 1m". It ends by switching the machine off: never run it
 * outside the emulated machine. */
typedef unsigned int u32;
typedef unsigned char u8;

#ifndef PGTEST_ROUNDS
#define PGTEST_ROUNDS 2
#endif

static long sys(long n, long a, long b, long c, long d, long e, long f)
{
    long ret;
    /* ebp is the sixth argument: pass it through the stack */
    __asm__ volatile("pushl %%ebp\n\tmovl %[f], %%ebp\n\tint $0x80\n\tpopl %%ebp"
                     : "=a"(ret)
                     : "a"(n), "b"(a), "c"(b), "d"(c), "S"(d), "D"(e), [f] "m"(f)
                     : "memory", "cc");
    return ret;
}

#define sys_exit(c)        sys(1, (c), 0, 0, 0, 0, 0)
#define sys_fork()         sys(2, 0, 0, 0, 0, 0, 0)
#define sys_write(fd, p, n) sys(4, (fd), (long)(p), (n), 0, 0, 0)
#define sys_waitpid(p, s, o) sys(7, (p), (long)(s), (o), 0, 0, 0)
#define sys_execve(p, a, e) sys(11, (long)(p), (long)(a), (long)(e), 0, 0, 0)
#define sys_reboot(cmd)    sys(88, 0xfee1dead, 672274793, (cmd), 0, 0, 0)
#define sys_munmap(p, n)   sys(91, (long)(p), (n), 0, 0, 0, 0)
#define sys_mprotect(p, n, f) sys(125, (long)(p), (n), (f), 0, 0, 0)
#define sys_yield()        sys(158, 0, 0, 0, 0, 0, 0)
#define sys_mmap2(n)       ((u8 *)sys(192, 0, (n), 3, 0x22, -1, 0))  /* read|write, private|anonymous */

static u32 strlen_(const char *s)
{
    u32 n = 0;
    while (s[n])
        n++;
    return n;
}

static void put(const char *s)
{
    sys_write(1, s, strlen_(s));
}

static void put_hex(const char *name, u32 v)
{
    char buf[12];
    int i;
    put(name);
    for (i = 0; i < 8; i++) {
        u32 d = (v >> (28 - 4 * i)) & 15;
        buf[i] = (char)(d < 10 ? '0' + d : 'A' + d - 10);
    }
    buf[8] = '\n';
    buf[9] = 0;
    put(buf);
}


#define O_DIRECT 040000
static u8 buf[65536] __attribute__((aligned(4096)));
static u32 seed=12345;
static u32 rnd(void){seed=seed*1103515245u+12345u;return seed>>8;}
static u32 now_ms(void){long tv[2];sys(78,(long)tv,0,0,0,0,0);return (u32)(tv[0]*1000+tv[1]/1000);}
static long xfer(int fd,u32 sect,u32 n,int wr){
  unsigned long long off=(unsigned long long)sect*512,res;
  sys(140,fd,(long)(u32)(off>>32),(long)(u32)off,(long)&res,0,0);
  return sys(wr?4:3,fd,(long)buf,(long)(n*512),0,0,0);
}
#define SECTORS 200000u
static u8 gen[SECTORS/8];  /* generation per 8 sectors */
static u32 bad;
static void check(u32 b,u32 n){u32 i,j;for(i=0;i<n;i++){u32*p=(u32*)(buf+i*4096);
  for(j=0;j<8;j++){ if(p[j*128]!=(b+i)*8+j) bad++; if(p[j*128+127]!=(((b+i)*8+j)^gen[b+i])) bad++; }}}
static void run(int argc){
  int fd; u32 k,t,b,n; long r;
  (void)argc;
  put("DISK start\n");
  fd=(int)sys(5,(long)"/dev/sda",2|O_DIRECT,0,0,0,0);
  t=now_ms(); while(fd<0 && now_ms()-t<15000){sys_yield();fd=(int)sys(5,(long)"/dev/sda",2|O_DIRECT,0,0,0,0);}
  put_hex("fd ",(u32)fd); if(fd<0){put("DISK end\n");sys_reboot(0x4321fedc);}
  t=now_ms(); for(k=0;k<600;k++){n=1+rnd()%8;b=rnd()%(SECTORS/8-8);r=xfer(fd,b*8,n*8,0);if(r!=(long)(n*4096))bad++;else check(b,n);}
  put_hex("random reads bad ",bad); put_hex(" ms ",now_ms()-t);
  t=now_ms(); for(k=0;k<400;k++){b=(k*16)%(SECTORS/8-16);r=xfer(fd,b*8,128,0);if(r!=65536)bad++;else check(b,16);}
  put_hex("sequential reads bad ",bad); put_hex(" ms ",now_ms()-t);
  t=now_ms(); for(k=0;k<400;k++){u32 i,j;b=rnd()%(SECTORS/8-8);n=1+rnd()%8;
    for(i=0;i<n;i++){gen[b+i]++;for(j=0;j<1024;j++)((u32*)(buf+i*4096))[j]=0;for(j=0;j<8;j++){((u32*)(buf+i*4096))[j*128]=(b+i)*8+j;((u32*)(buf+i*4096))[j*128+127]=((b+i)*8+j)^gen[b+i];}}
    r=xfer(fd,b*8,n*8,1);if(r!=(long)(n*4096))bad++; if(k%8==0) sys(118,fd,0,0,0,0,0);
    if(k%3==0){r=xfer(fd,b*8,n*8,0);if(r!=(long)(n*4096))bad++;else check(b,n);}}
  put_hex("random writes bad ",bad); put_hex(" ms ",now_ms()-t);
  sys(118,fd,0,0,0,0,0);
  for(b=0;b+16<=SECTORS/8;b+=16){r=xfer(fd,b*8,128,0);if(r!=65536)bad++;else check(b,16);}
  put_hex("DISK done bad ",bad); put("DISK end\n");
  for(k=0;k<2000;k++)sys_yield();
  sys_reboot(0x4321fedc); for(;;)sys_yield();
}
/* the kernel starts a program with argc, argv and the environment on the stack */
__asm__(".globl _start\n_start:\n\tmovl (%esp), %eax\n\tleal 4(%esp), %edx\n\tandl $-16, %esp\n\tpushl %edx\n\tpushl %eax\n\tcall run_entry\n");
void run_entry(int argc, char **argv) __attribute__((used));
void run_entry(int argc, char **argv)
{
    (void)argv;
    run(argc);
}
