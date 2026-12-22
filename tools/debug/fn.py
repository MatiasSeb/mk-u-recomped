import re,sys,glob
N='zero at v0 v1 a0 a1 a2 a3 t0 t1 t2 t3 t4 t5 t6 t7 s0 s1 s2 s3 s4 s5 s6 s7 t8 t9 k0 k1 gp sp fp ra'.split()
for w in sys.argv[1:]:
    for f in glob.glob('build/gen/funcs_*.c'):
        m=re.search(r'^void f_%s(_orig)?\(Ctx \*c\) \{\n(.*?)^\}'%w,open(f).read(),re.M|re.S)
        if m:
            t=re.sub(r'c->r\[(\d+)\]',lambda m:'$'+N[int(m[1])],m[2])
            t=re.sub(r'\{ \$ra = (0x\w+)u; ?;? ?',r'{ ',t); t=t.replace('$zero | ','').replace(' | $zero','')
            print('=== f_'+w); print(t)
