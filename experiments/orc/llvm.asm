<execute>:
   0:	push   r15
   2:	push   r14
   4:	push   r13
   6:	push   r12
   8:	push   rsi
   9:	push   rdi
   a:	push   rbp
   b:	push   rbx
   c:	sub    rsp,0x68
  10:	vmovapd XMMWORD PTR [rsp+0x50],xmm9
  16:	vmovapd XMMWORD PTR [rsp+0x40],xmm8
  1c:	vmovapd XMMWORD PTR [rsp+0x30],xmm7
  22:	vmovapd XMMWORD PTR [rsp+0x20],xmm6
  28:	mov    rsi,rcx
  2b:	movabs rax,0x0
			2d: IMAGE_REL_AMD64_ADDR64	inkfuse_malloc
  35:	xor    ecx,ecx
  37:	call   rax
  39:	mov    rax,QWORD PTR [rsi]
  3c:	mov    rdi,QWORD PTR [rax]
  3f:	mov    rbx,QWORD PTR [rax+0x8]
  43:	cmp    rdi,rbx
  46:	jae    106 <execute+0x106>
  4c:	mov    rax,QWORD PTR [rsi+0x8]
  50:	mov    rax,QWORD PTR [rax]
  53:	mov    r14,QWORD PTR [rax]
  56:	mov    rax,QWORD PTR [rsi+0x10]
  5a:	mov    rax,QWORD PTR [rax]
  5d:	mov    r15,QWORD PTR [rax]
  60:	mov    rax,QWORD PTR [rsi+0x18]
  64:	mov    rax,QWORD PTR [rax]
  67:	mov    r12,QWORD PTR [rax]
  6a:	mov    rax,QWORD PTR [rsi+0x20]
  6e:	mov    rax,QWORD PTR [rax]
  71:	mov    r13,QWORD PTR [rax]
  74:	mov    ebp,0xffffddc2
  79:	movabs rax,0x0
			7b: IMAGE_REL_AMD64_ADDR64	.rdata
  83:	vmovsd xmm6,QWORD PTR [rax]
  87:	movabs rax,0x8
			89: IMAGE_REL_AMD64_ADDR64	.rdata
  91:	vmovsd xmm7,QWORD PTR [rax]
  95:	movabs rax,0x10
			97: IMAGE_REL_AMD64_ADDR64	.rdata
  9f:	vmovsd xmm8,QWORD PTR [rax]
  a3:	jmp    b8 <execute+0xb8>
  a5:	data16 cs nop WORD PTR [rax+rax*1+0x0]
  b0:	inc    rdi
  b3:	cmp    rbx,rdi
  b6:	je     106 <execute+0x106>
  b8:	vucomisd xmm6,QWORD PTR [r13+rdi*8+0x0]
  bf:	jbe    b0 <execute+0xb0>
  c1:	vmovsd xmm0,QWORD PTR [r15+rdi*8]
  c7:	vucomisd xmm0,xmm7
  cb:	jb     b0 <execute+0xb0>
  cd:	vucomisd xmm8,xmm0
  d1:	jb     b0 <execute+0xb0>
  d3:	mov    eax,DWORD PTR [r12+rdi*4]
  d7:	add    eax,ebp
  d9:	cmp    eax,0x16d
  de:	jae    b0 <execute+0xb0>
  e0:	vmulsd xmm9,xmm0,QWORD PTR [r14+rdi*8]
  e6:	mov    rax,QWORD PTR [rsi+0x98]
  ed:	mov    rcx,QWORD PTR [rax]
  f0:	movabs rax,0x0
			f2: IMAGE_REL_AMD64_ADDR64	ht_nk_lookup
  fa:	call   rax
  fc:	vaddsd xmm0,xmm9,QWORD PTR [rax]
 100:	vmovsd QWORD PTR [rax],xmm0
 104:	jmp    b0 <execute+0xb0>
 106:	xor    eax,eax
 108:	vmovaps xmm6,XMMWORD PTR [rsp+0x20]
 10e:	vmovaps xmm7,XMMWORD PTR [rsp+0x30]
 114:	vmovaps xmm8,XMMWORD PTR [rsp+0x40]
 11a:	vmovaps xmm9,XMMWORD PTR [rsp+0x50]
 120:	add    rsp,0x68
 124:	pop    rbx
 125:	pop    rbp
 126:	pop    rdi
 127:	pop    rsi
 128:	pop    r12
 12a:	pop    r13
 12c:	pop    r14
 12e:	pop    r15
 130:	ret
