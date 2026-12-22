import re,sys,glob
sys.argv,a=[sys.argv[0]],sys.argv[1:]
pat,n=a[0],int(a[1])
for f in sorted(glob.glob('build/gen/funcs_*.c')):
    L=open(f).read().split('\n')
    for i,l in enumerate(L):
        if re.search(pat,l): print('---',f,i+1); print('\n'.join(x.replace('c->r','r')[:140] for x in L[max(0,i-n):i+int(a[2])]))
