"""Function (from the recompiler's list) holding each address. usage: who.py <frontend|campaign|versus> <hex address> ..."""
import re,bisect,sys
s=sorted({int(x,16) for x in re.findall(r'sub_([0-9A-F]{8})',open('generated/%s/x86_func_mapping.cpp'%sys.argv[1]).read())})
for a in sys.argv[2:]:
    v=int(a,16); i=bisect.bisect_right(s,v)-1; print(a,'in %X'%s[i],'next %X'%(s[i+1] if i+1<len(s) else 0))
