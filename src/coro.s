; coro_switch(&saved_sp, new_sp)
	.module	coro
	.export	_coro_switch, _coro_start
	.segment	text
	.align.v

_coro_switch:
	ld_s	rz,r3
	nop
	mv_s	r31,r2
	and	#-16,r31
	sub	#16,r31
	st_v	v3,(r31)
	sub	#16,r31
	st_v	v4,(r31)
	sub	#16,r31
	st_v	v5,(r31)
	sub	#16,r31
	st_v	v6,(r31)
	mv_s	r28,r4
	mv_s	r29,r5
	mv_s	r30,r6
	mv_s	r2,r7
	sub	#16,r31
	st_v	v1,(r31)
	mv_s	r3,r4
	sub	#16,r31
	st_v	v1,(r31)
	st_s	r31,(r0)
	mv_s	r1,r31
	nop
	ld_v	(r31),v2
	add	#16,r31
	ld_v	(r31),v1
	add	#16,r31
	ld_v	(r31),v6
	add	#16,r31
	ld_v	(r31),v5
	add	#16,r31
	ld_v	(r31),v4
	add	#16,r31
	ld_v	(r31),v3
	nop
	mv_s	r8,r3
	mv_s	r4,r28
	mv_s	r5,r29
	mv_s	r6,r30
	mv_s	r7,r31
	st_s	r3,rz
	nop
	nop
	rts
	nop
	nop

; coro_start(stack_top, entry): lays out a first frame and returns its sp
_coro_start:
	and	#-16,r0
	sub	#16,r0
	mv_s	r0,r7
	mv_s	#0,r4
	mv_s	#0,r5
	mv_s	#0,r6
	sub	#80,r0
	st_v	v1,(r0)
	mv_s	r1,r4
	sub	#16,r0
	st_v	v1,(r0)
	nop
	rts
	nop
	nop
