"""Expected results for the Calculator's tests, worked out by something else: mpmath with 80 digits, Python's fractions
and whole numbers. Run: uv run --no-project --with mpmath python oracle.py oracle.inc"""
from mpmath import mp, mpf, sin, cos, tan, asin, acos, atan, sinh, cosh, tanh, asinh, acosh, atanh, log, exp, sqrt, cbrt, factorial, gamma, pi, e, degrees, radians, power
from decimal import Decimal, ROUND_HALF_UP, getcontext
import sys, json
mp.dps=80; getcontext().prec=80
def fmt(v, D=15):
    d=Decimal(mp.nstr(v,60,strip_zeros=False)) if not isinstance(v,(int,Decimal)) else Decimal(v)
    if abs(d)<Decimal(10)**-55: return "0"
    e10=d.adjusted()
    def trim(s):
        return s.rstrip('0').rstrip('.') if '.' in s else s
    def expo():
        x=e10
        for _ in range(2):
            sig=max(1,D-1-len(str(abs(x))))
            m=(abs(d).scaleb(-x)).quantize(Decimal(1).scaleb(-(sig-1)),ROUND_HALF_UP)
            if m>=10: x+=1; continue
            return ('-' if d<0 else '')+trim(format(m,'f'))+'e'+str(x)
    if e10>=D or e10<1-D: return expo()
    q=abs(d).quantize(Decimal(1).scaleb(-(D-max(1,e10+1))),ROUND_HALF_UP)
    s=trim(format(q,'f'))
    ip,_,fp=s.partition('.')
    if len(ip)>D: return expo()
    return ('-' if d<0 else '')+format(int(ip),',')+('.'+fp if fp else '')
rows=[]
def r(keys,v): rows.append((keys,fmt(v)))
deg=lambda f,x: f(mpf(x)*pi/180)
for a in (1,10,15,18,22.5,37,45,72,89.9,100,123.456,271,-33,1000):
    s=repr(a) if a>=0 else repr(-a)+'n'
    r(f"{s}[sin]",deg(sin,repr(a))); r(f"{s}[cos]",deg(cos,repr(a))); r(f"{s}[tan]",deg(tan,repr(a)))
for x in ("0.1","0.25","0.7","0.999","-0.4"):
    s=x if x[0]!='-' else x[1:]+'n'
    r(f"{s}[asin]",asin(mpf(x))*180/pi); r(f"{s}[acos]",acos(mpf(x))*180/pi); r(f"{s}[atan]",atan(mpf(x))*180/pi)
    r(f"{s}[atanh]",atanh(mpf(x)))
for x in ("0.5","1","2","3.7","10"):
    r(f"{x}[sinh]",sinh(mpf(x))); r(f"{x}[cosh]",cosh(mpf(x))); r(f"{x}[tanh]",tanh(mpf(x))); r(f"{x}[asinh]",asinh(mpf(x)))
    r(f"{x}[exp]",exp(mpf(x))); r(f"{x}[ln]",log(mpf(x))); r(f"{x}[log10]",log(mpf(x))/log(mpf(10))); r(f"{x}[log2]",log(mpf(x))/log(mpf(2)))
    r(f"{x}[sqrt]",sqrt(mpf(x))); r(f"{x}[cbrt]",mpf(x)**(mpf(1)/3)); r(f"{x}[exp10]",power(10,mpf(x))); r(f"{x}[exp2]",power(2,mpf(x)))
for x in ("1.5","2","7.25"): r(f"{x}[acosh]",acosh(mpf(x)))
for n in (0,1,5,10,17,18,20,52,69,100,170): r(f"{n}[fact]",int(factorial(n)))
for x in ("0.5","2.5","1.5"): r(f"{x}[fact]",gamma(mpf(x)+1))
r("0.5n[fact]",gamma(mpf("0.5")))
for a,b in (("2","0.5"),("2","10"),("1.1","10"),("0.1","3"),("9","1.5"),("2","0.1"),("7","0.3"),("2.5","2.5"),("10","20"),("3","40"),("1.0000001","1000")):
    r(f"{a}^{b}=",power(mpf(a),mpf(b)))
r("2^3n=",mpf(1)/8); r("10[root]3=",mpf(10)**(mpf(1)/3)); r("100[root]7=",mpf(100)**(mpf(1)/7)); r("50[logy]3=",log(mpf(50))/log(mpf(3)))
r("3[ypow]5=",mpf(125)); r("0.5[ypow]7=",sqrt(mpf(7)))
r("[pi]*2=",2*pi); r("[pi][sq]",pi*pi); r("[e][cube]",e**3); r("[pi]/7+[e]=",pi/7+e); r("2[pi]=",2*pi)
r("(1+5[sqrt])/2=",(1+sqrt(mpf(5)))/2); r("(3+4)*(2-7)=",-35); r("2^(1+3)*(5-2)=",48); r("1/(2+3/(4+5/6))=",mpf(1)/(2+mpf(3)/(4+mpf(5)/6)))
r("1[ee]10+1=",10**10+1); r("6.02214076[ee]23*2=",Decimal("1.204428152e24")); r("1.6[ee]19n/1.6[ee]19n=",1)
r("12345678*87654321=",12345678*87654321); r("999999999999999*2=",999999999999999*2); r("1/7=",mpf(1)/7); r("22/7-[pi]=",mpf(22)/7-pi)
r("0.00000000000001*3=",Decimal("3e-14")); r("0.00000000000001/4=",Decimal("2.5e-15")); r("100000000000000/3=",mpf(10)**14/3)
sci=rows
from fractions import Fraction as F
import random
random.seed(27)
def fr(v,D):   # an exact fraction, 80 digits are plenty for 15
    return fmt(Decimal(v.numerator)/Decimal(v.denominator),D)
dec=[("0.1+0.2=",9),("0.1+0.2-0.3=",9),("0.3-0.1-0.1-0.1=",9),("1.1*1.1=",9),("1.005*1000=",9),("4.35*100=",9),("1.15+2.30=",9),("0.7+0.1=",9),("0.07*100=",9),("8.1/3=",9),("1/3*3=",9),("2/3+1/3=",9),
     ("0.1*3-0.3=",15),("9.95-9.9=",15),("1.1+2.2=",15),("3*1.1=",15),("0.57*100=",15),("1000000.1-1000000=",15),("123456789.123456+0.000001=",15),("1/3+1/3+1/3=",15),("1/49*49=",15),("5/9*9/5=",15)]
def ev(k):
    import re
    return eval(re.sub(r"(\d+(?:\.\d+)?)",r"F('\1')",k.rstrip("=")))
rows=[]
for k,D in dec: rows.append((k,D,fr(ev(k),D)))
for i in range(240):
    D=9 if i%2 else 15
    n=random.randint(2,5); k=""
    for j in range(n):
        digits=random.randint(1,8 if D==9 else 13); p=random.randint(0,digits)
        t=str(random.randint(1,10**digits-1)).rjust(digits,"0"); t=(t[:p].lstrip("0") or "0")+("."+t[p:] if p<digits else "")
        if F(t)==0: t="7"
        k+=t+(random.choice("+-*/") if j<n-1 else "")
    rows.append((k+"=",D,fr(ev(k),D)))
decrows=rows
M=2**64
def sgn(v): v%=M; return v-M if v>=M//2 else v
def pf(v,b): 
    v%=M
    return "0x%X"%v if b==16 else "%o"%v if b==8 else format(sgn(v),",")
def quo(a,b): a,b=sgn(a),sgn(b); q=abs(a)//abs(b); return -q if (a<0)!=(b<0) else q
ops={"+":lambda a,b:a+b,"-":lambda a,b:a-b,"*":lambda a,b:a*b,"/":quo,"&":lambda a,b:(a%M)&(b%M),"|":lambda a,b:(a%M)|(b%M),"^":lambda a,b:(a%M)^(b%M),"[nor]":lambda a,b:~((a%M)|(b%M)),
     "<":lambda a,b:(a%M)<<(b%M) if (b%M)<64 else 0,">":lambda a,b:(a%M)>>(b%M) if (b%M)<64 else 0}
def swap(v,n): 
    v%=M; m=(1<<n)-1; out=0
    for i in range(0,64,2*n): out|=((v>>i)&m)<<(i+n)|((v>>(i+n))&m)<<i
    return out
un={"[shl1]":lambda v:v<<1,"[shr1]":lambda v:(v%M)>>1,"[rol]":lambda v:(v%M)<<1|(v%M)>>63,"[ror]":lambda v:(v%M)>>1|((v%M)&1)<<63,"[ones]":lambda v:~v,"[twos]":lambda v:-v,"[byteflip]":lambda v:swap(v,8),"[wordflip]":lambda v:swap(v,16)}
prog=[]
def typed(v,b): return "%X"%v if b==16 else "%o"%v if b==8 else str(v)
for i in range(260):
    b=random.choice((8,10,16)); top=2**random.choice((4,8,16,32,48,63))-1
    x=random.randint(0,top)
    if i%3==0:
        k=random.choice(list(un)); prog.append((typed(x,b)+k,b,pf(un[k](x),b)))
    else:
        o=random.choice(list(ops)); y=random.randint(1,70) if o in "<>" else random.randint(1,top)
        prog.append((typed(x,b)+o+typed(y,b)+"=",b,pf(ops[o](x,y),b)))
def q(t): return json.dumps(t,ensure_ascii=False)
o=open(sys.argv[1],"w")
o.write("""// Made by oracle.py (mpmath, fractions and Python's whole numbers): don't edit, run it again.
//   uv run --no-project --with mpmath python apps/calculator/tests/oracle.py apps/calculator/tests/oracle.inc
struct DecimalRow { const char *keys; int digits; const char *display; };
struct ProgRow { const char *keys; int base; const char *display; };
static const DecimalRow scientificRows[] = {
""")
for k,d in sci: o.write("    {%s, 15, %s},\n"%(q(k),q(d)))
o.write("};\nstatic const DecimalRow decimalRows[] = {\n")
for k,D,d in decrows: o.write("    {%s, %d, %s},\n"%(q(k),D,q(d)))
o.write("};\nstatic const ProgRow programmerRows[] = {\n")
for k,b,d in prog: o.write("    {%s, %d, %s},\n"%(q(k),b,q(d)))
o.write("};\n")
print(len(sci),len(decrows),len(prog))
