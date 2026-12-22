; void terrain_run(const quad *q, int n)
	.module	terrain
	.export	_terrain_run
	.import	_terrain_slow, _mdPers4, _mdDrawPoly
	.segment	text
	.align.v

_trun = $20100c80		; MemLocalScratch
T_ORG = 0
T_FOG = 16			; start, slope, cull limit, cull sense
T_EDGE = 32			; field shift, mask, table of first edges, of second edges
T_MISC = 48			; light table, lowest y, upright mask, fog colour
T_TAB = 64			; ax, ay, az, textures
T_CAM = 80
T_SCR = 128
T_COL = 176
T_UV = 192
T_DRAWN = 208
T_W1 = 212
T_GTYPE = 216
T_TYPE = 220

_terrain_run:
	ld_s	rz,r2
	sub	#16,r31
	st_v	v3,(r31)
	sub	#16,r31
	st_v	v4,(r31)
	sub	#16,r31
	st_v	v5,(r31)
	sub	#16,r31
	st_v	v6,(r31)
	mv_s	r0,r12
	mv_s	r1,r13
	mv_s	r29,r3
	sub	#16,r31
	st_v	v0,(r31)

next:
	sub	#1,r13
	bra	lt,done
	ld_s	(r12),r19
	add	#4,r12
	ld_s	(r12),r23
	add	#4,r12
	ld_v	_trun+T_EDGE,v2
	nop
	ld_v	_trun+T_FOG,v1
	ls	>>r8,r19,r0
	and	r9,r0
	sub	r6,r0
	eor	r7,r0
	bra	lt,next
	nop
	nop
; corner and edges
	copy	r19,r24
	bits	#3,>>#18,r24		; w - 1
	add	#1,r24
	asl	#4,r24
	add	r10,r24			; first edge
	ld_v	(r24),v5		; r23 lost
	copy	r19,r26
	bits	#3,>>#22,r26		; h - 1
	add	#1,r26
	mv_s	r26,r29
	asl	#4,r26
	add	r11,r26
	ld_v	(r26),v6
	nop
	ld_v	_trun+T_MISC,v0		; light, ymin, upright, fog colour
	nop
	ld_v	_trun+T_TAB,v1		; ax, ay, az, textures
	and	r29,r2
	sub	r1,r2
	copy	r19,r3
	bits	#7,>>#10,r3
	add	r3,r2			; row above ymin
	asl	#4,r2
	add	r2,r5
	copy	r19,r3
	bits	#4,>>#0,r3
	asl	#4,r3
	add	r3,r4
	copy	r19,r3
	bits	#4,>>#5,r3
	asl	#4,r3
	add	r3,r6
	ld_v	_trun+T_ORG,v4
	nop
	ld_v	(r4),v2
	nop
	add	r8,r16
	add	r9,r17
	add	r10,r18
	ld_v	(r5),v2
	nop
	add	r8,r16
	add	r9,r17
	add	r10,r18
	ld_v	(r6),v2
	nop
	add	r8,r16
	add	r9,r17
	add	r10,r18
; corners, near test
	mv_s	#$80000,r11		; near plane
	add	r22,r18,r4
	add	r26,r18,r5
	add	r26,r4,r6
	sub	r11,r18,r0
	sub	r11,r4,r1
	sub	r11,r5,r2
	sub	r11,r6,r3
	and	r0,r1,r7
	and	r2,r7
	and	r3,r7
	bra	lt,next			; all behind
	or	r0,r1
	or	r2,r1
	or	r3,r1
	mv_s	r1,r29			; negative if any is behind
	mv_s	#_trun+T_CAM,r0
	st_s	r16,(r0)
	add	#4,r0
	st_s	r17,(r0)
	add	#4,r0
	st_s	r18,(r0)
	add	#4,r0
	add	r20,r16,r1
	st_s	r1,(r0)
	add	#4,r0
	add	r21,r17,r2
	st_s	r2,(r0)
	add	#4,r0
	st_s	r4,(r0)
	add	#4,r0
	add	r24,r16,r3
	st_s	r3,(r0)
	add	#4,r0
	add	r25,r17,r3
	st_s	r3,(r0)
	add	#4,r0
	st_s	r5,(r0)
	add	#4,r0
	add	r24,r1
	st_s	r1,(r0)
	add	#4,r0
	add	r25,r2
	st_s	r2,(r0)
	add	#4,r0
	st_s	r6,(r0)
; texture coordinates
	sub	#8,r12
	ld_s	(r12),r19
	add	#8,r12
	copy	r19,r5
	bits	#3,>>#18,r5
	add	#1,r5
	asl	#26,r5
	copy	r19,r6
	bits	#3,>>#22,r6
	add	#1,r6
	asl	#10,r6
	or	r5,r6,r7
	mv_s	#0,r4
	st_v	v1,_trun+T_UV
; light
	sub	#4,r12
	ld_s	(r12),r23
	add	#4,r12
	ld_v	_trun+T_MISC,v0
	nop
	copy	r23,r1
	bits	#7,>>#8,r1
	asl	#2,r1
	add	r1,r0
	ld_s	(r0),r24
	nop
	nop
	st_s	r23,_trun+T_W1
	btst	#17,r23
	bra	eq,lit
	nop
	nop
	mv_s	#$ffffff00,r24
lit:
	cmp	#0,r29
	bra	lt,slow
	nop
	nop
; project
	mv_s	#_trun+T_CAM,r0
	jsr	_mdPers4
	mv_s	#_trun+T_SCR,r1
	nop
; screen and guard band
	mv_s	#_trun+T_SCR,r0
	ld_s	(r0),r4
	add	#4,r0
	ld_s	(r0),r5
	add	#8,r0
	copy	r4,r1			; and of x
	sub	r4,#5119,r2		; and of 319.9 - x
	add	#$4000,r4,r3		; or of x + 1024 pixels
	copy	r5,r6			; the same for y
	sub	r5,#3839,r7
	add	#$4000,r5,r5
	or	r5,r3
	ld_s	(r0),r4
	add	#4,r0
	ld_s	(r0),r5
	add	#8,r0
	and	r4,r1
	sub	r4,#5119,r8
	and	r8,r2
	add	#$4000,r4
	or	r4,r3
	and	r5,r6
	sub	r5,#3839,r8
	and	r8,r7
	add	#$4000,r5
	or	r5,r3
	ld_s	(r0),r4
	add	#4,r0
	ld_s	(r0),r5
	add	#8,r0
	and	r4,r1
	sub	r4,#5119,r8
	and	r8,r2
	add	#$4000,r4
	or	r4,r3
	and	r5,r6
	sub	r5,#3839,r8
	and	r8,r7
	add	#$4000,r5
	or	r5,r3
	ld_s	(r0),r4
	add	#4,r0
	ld_s	(r0),r5
	add	#8,r0
	and	r4,r1
	sub	r4,#5119,r8
	and	r8,r2
	add	#$4000,r4
	or	r4,r3
	and	r5,r6
	sub	r5,#3839,r8
	and	r8,r7
	add	#$4000,r5
	or	r5,r3
	or	r2,r1
	or	r6,r1
	or	r7,r1
	bra	lt,next			; not on the screen
	and	#$ffff8000,r3
	nop
	bra	ne,slow
	nop
	nop
; fog
	ld_v	_trun+T_FOG,v1
	nop
	mv_s	#_trun+T_CAM+8,r8
	mv_s	#_trun+T_COL,r9
	mv_s	#255,r11
	mv_s	r11,r17
	ld_s	(r8),r0
	add	#12,r8
	asr	#16,r0
	sub	r4,r0
	mul	r5,r0,>>#16,r0
	nop
	asr	#31,r0,r1		; 0 at least
	eor	#-1,r1
	and	r1,r0
	sub	r11,r0			; 255 at most
	asr	#31,r0,r1
	and	r1,r0
	add	r11,r0
	and	r0,r17
	or	r24,r0
	st_s	r0,(r9)
	add	#4,r9
	ld_s	(r8),r0
	add	#12,r8
	asr	#16,r0
	sub	r4,r0
	mul	r5,r0,>>#16,r0
	nop
	asr	#31,r0,r1		; 0 at least
	eor	#-1,r1
	and	r1,r0
	sub	r11,r0			; 255 at most
	asr	#31,r0,r1
	and	r1,r0
	add	r11,r0
	and	r0,r17
	or	r24,r0
	st_s	r0,(r9)
	add	#4,r9
	ld_s	(r8),r0
	add	#12,r8
	asr	#16,r0
	sub	r4,r0
	mul	r5,r0,>>#16,r0
	nop
	asr	#31,r0,r1		; 0 at least
	eor	#-1,r1
	and	r1,r0
	sub	r11,r0			; 255 at most
	asr	#31,r0,r1
	and	r1,r0
	add	r11,r0
	and	r0,r17
	or	r24,r0
	st_s	r0,(r9)
	add	#4,r9
	ld_s	(r8),r0
	add	#12,r8
	asr	#16,r0
	sub	r4,r0
	mul	r5,r0,>>#16,r0
	nop
	asr	#31,r0,r1		; 0 at least
	eor	#-1,r1
	and	r1,r0
	sub	r11,r0			; 255 at most
	asr	#31,r0,r1
	and	r1,r0
	add	r11,r0
	and	r0,r17
	or	r24,r0
	st_s	r0,(r9)
	add	#4,r9
; send
	ld_s	_trun+T_DRAWN,r5
	ld_s	_trun+T_TYPE,r0
	add	#1,r5
	st_s	r5,_trun+T_DRAWN
	cmp	r11,r17
	bra	ne,send
	nop
	nop
	ld_v	_trun+T_MISC,v1		; all fog
	nop
	mv_s	r7,r4
	mv_s	r7,r5
	mv_s	r7,r6
	st_v	v1,_trun+T_COL
	ld_s	_trun+T_GTYPE,r0
	nop
send:
	ld_s	_trun+T_TAB+12,r3
	and	#255,r23
	asl	#3,r23
	add	r23,r3
	mv_s	#_trun+T_SCR,r1
	mv_s	#_trun+T_COL,r2
	jsr	_mdDrawPoly
	mv_s	#_trun+T_UV,r4
	nop
	bra	next
	nop
	nop

slow:
	jsr	_terrain_slow
	mv_s	r24,r0
	nop
	bra	next
	nop
	nop

done:
	ld_v	(r31),v0
	add	#16,r31
	mv_s	r3,r29
	ld_v	(r31),v6
	add	#16,r31
	ld_v	(r31),v5
	add	#16,r31
	ld_v	(r31),v4
	add	#16,r31
	ld_v	(r31),v3
	add	#16,r31
	st_s	r2,rz
	nop
	nop
	rts
	nop
	nop
