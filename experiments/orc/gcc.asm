<execute>:
   2e7731430:	push   r14
   2e7731432:	push   r13
   2e7731434:	push   r12
   2e7731436:	push   rbp
   2e7731437:	push   rdi
   2e7731438:	push   rsi
   2e7731439:	push   rbx
   2e773143a:	sub    rsp,0x60
   2e773143e:	vmovups XMMWORD PTR [rsp+0x20],xmm6
   2e7731444:	vmovups XMMWORD PTR [rsp+0x30],xmm7
   2e773144a:	vmovups XMMWORD PTR [rsp+0x40],xmm8
   2e7731450:	vmovups XMMWORD PTR [rsp+0x50],xmm9
   2e7731456:	mov    rdi,rcx
   2e7731459:	xor    ecx,ecx
   2e773145b:	call   2e7731540 <inkfuse_malloc>
   2e7731460:	mov    rax,QWORD PTR [rdi]
   2e7731463:	mov    rbx,QWORD PTR [rax]
   2e7731466:	mov    rbp,QWORD PTR [rax+0x8]
   2e773146a:	cmp    rbx,rbp
   2e773146d:	jae    2e773150e <execute+0xde>
   2e7731473:	mov    rax,QWORD PTR [rdi+0x8]
   2e7731477:	vmovsd xmm9,QWORD PTR [rip+0x2b89]        # 2e7734008 <.rdata+0x8>
   2e773147f:	vmovsd xmm8,QWORD PTR [rip+0x2b89]        # 2e7734010 <.rdata+0x10>
   2e7731487:	mov    rax,QWORD PTR [rax]
   2e773148a:	mov    rsi,QWORD PTR [rax]
   2e773148d:	mov    rax,QWORD PTR [rdi+0x10]
   2e7731491:	mov    rax,QWORD PTR [rax]
   2e7731494:	mov    r13,QWORD PTR [rax]
   2e7731497:	mov    rax,QWORD PTR [rdi+0x18]
   2e773149b:	mov    rax,QWORD PTR [rax]
   2e773149e:	mov    r14,QWORD PTR [rax]
   2e77314a1:	mov    rax,QWORD PTR [rdi+0x20]
   2e77314a5:	mov    rax,QWORD PTR [rax]
   2e77314a8:	mov    r12,QWORD PTR [rax]
   2e77314ab:	nop    DWORD PTR [rax+rax*1+0x0]
   2e77314b0:	vmovsd xmm6,QWORD PTR [r13+rbx*8+0x0]
   2e77314b7:	vcomisd xmm6,QWORD PTR [rip+0x2b41]        # 2e7734000 <.rdata>
   2e77314bf:	setae  al
   2e77314c2:	vcomisd xmm9,xmm6
   2e77314c6:	setae  dl
   2e77314c9:	and    eax,edx
   2e77314cb:	vcomisd xmm8,QWORD PTR [r12+rbx*8]
   2e77314d1:	seta   dl
   2e77314d4:	test   al,dl
   2e77314d6:	je     2e7731505 <execute+0xd5>
   2e77314d8:	mov    eax,DWORD PTR [r14+rbx*4]
   2e77314dc:	sub    eax,0x223e
   2e77314e1:	cmp    eax,0x16c
   2e77314e6:	ja     2e7731505 <execute+0xd5>
   2e77314e8:	mov    rax,QWORD PTR [rdi+0x98]
   2e77314ef:	vmovsd xmm7,QWORD PTR [rsi+rbx*8]
   2e77314f4:	mov    rcx,QWORD PTR [rax]
   2e77314f7:	call   2e7731548 <ht_nk_lookup>
   2e77314fc:	vfmadd213sd xmm7,xmm6,QWORD PTR [rax]
   2e7731501:	vmovsd QWORD PTR [rax],xmm7
   2e7731505:	add    rbx,0x1
   2e7731509:	cmp    rbp,rbx
   2e773150c:	jne    2e77314b0 <execute+0x80>
   2e773150e:	vmovups xmm6,XMMWORD PTR [rsp+0x20]
   2e7731514:	vmovups xmm7,XMMWORD PTR [rsp+0x30]
   2e773151a:	xor    eax,eax
   2e773151c:	vmovups xmm8,XMMWORD PTR [rsp+0x40]
   2e7731522:	vmovups xmm9,XMMWORD PTR [rsp+0x50]
   2e7731528:	add    rsp,0x60
   2e773152c:	pop    rbx
   2e773152d:	pop    rsi
   2e773152e:	pop    rdi
   2e773152f:	pop    rbp
   2e7731530:	pop    r12
   2e7731532:	pop    r13
   2e7731534:	pop    r14
   2e7731536:	ret
   2e7731537:	nop
   2e7731538:	nop
   2e7731539:	nop
   2e773153a:	nop
   2e773153b:	nop
   2e773153c:	nop
   2e773153d:	nop
   2e773153e:	nop
   2e773153f:	nop
