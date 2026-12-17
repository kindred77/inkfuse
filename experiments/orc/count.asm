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
  46:	jae    113 <execute+0x113>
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
  b6:	je     113 <execute+0x113>
  b8:	vmovsd xmm0,QWORD PTR [r15+rdi*8]
  be:	mov    eax,DWORD PTR [r12+rdi*4]
  c2:	add    eax,ebp
  c4:	xor    ecx,ecx
  c6:	vucomisd xmm6,xmm0
  ca:	setae  cl
  cd:	xor    edx,edx
  cf:	vucomisd xmm7,QWORD PTR [r13+rdi*8+0x0]
  d6:	seta   dl
  d9:	vucomisd xmm0,xmm8
  de:	sbb    edx,0xffffffff
  e1:	cmp    eax,0x16d
  e6:	adc    ecx,edx
  e8:	cmp    ecx,0x4
  eb:	jne    b0 <execute+0xb0>
  ed:	vmulsd xmm9,xmm0,QWORD PTR [r14+rdi*8]
  f3:	mov    rax,QWORD PTR [rsi+0x98]
  fa:	mov    rcx,QWORD PTR [rax]
  fd:	movabs rax,0x0
			ff: IMAGE_REL_AMD64_ADDR64	ht_nk_lookup
 107:	call   rax
 109:	vaddsd xmm0,xmm9,QWORD PTR [rax]
 10d:	vmovsd QWORD PTR [rax],xmm0
 111:	jmp    b0 <execute+0xb0>
 113:	xor    eax,eax
 115:	vmovaps xmm6,XMMWORD PTR [rsp+0x20]
 11b:	vmovaps xmm7,XMMWORD PTR [rsp+0x30]
 121:	vmovaps xmm8,XMMWORD PTR [rsp+0x40]
 127:	vmovaps xmm9,XMMWORD PTR [rsp+0x50]
 12d:	add    rsp,0x68
 131:	pop    rbx
 132:	pop    rbp
 133:	pop    rdi
 134:	pop    rsi
 135:	pop    r12
 137:	pop    r13
 139:	pop    r14
 13b:	pop    r15
 13d:	ret
