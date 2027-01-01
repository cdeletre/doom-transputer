-- r_innera.s -- R_DrawColumn, R_DrawSpan (r_inner.c), R_DrawFuzzColumn et
-- FixedMul ecrits a la main
-- pour Helios C 2.08 (T800), avec -DDOOM_ASM.
-- Memes pixels que les versions C de r_inner.c, au bit pres.
-- - Fonctions feuilles, petite pile : pas de controle de pile.
-- - Pas de RANGECHECK (les demos n'y passent jamais ; la version C le garde).
-- - R_DrawColumn : si toute la colonne reste dans 0..127 de la texture
--   (frac, pas et dernier frac entre 0 et 128<<16), la boucle saute le
--   masque & 127, qui ne change alors rien. Pixels suivants par ldnlp 80
--   (320 octets) au lieu de adc 320 ; compteur de groupes de 4 pixels.
-- - R_DrawSpan : l'indice du texel reste sur la pile du processeur
--   (la version C le range puis le relit) ; meme table ds_ytab.
-- - R_DrawFuzzColumn (r_draw.c) et FixedMul (m_fixed.c) sont ici aussi,
--   pour tourner en RAM interne avec -fastcode.
-- - Pas d'en-tete de nom (#60f360f3) : il ne sert qu'au debogueur, et la
--   place en RAM interne compte.
-- Squelette du module : c -S de r_inner.c.
-- DOOM : id Software, GPL v2.
	align
	module	-1
.ModStart:
	word	#60f160f1
	word	.ModEnd-.ModStart
	blkb	31,"r_innera.s" byte 0
	word	modnum
	word	1
	word	.MaxData
	init
	align
.R_DrawColumn:
-- locales : 0 frac, 1 pas, 2 source, 3 colormap, 4 dest, 5 compte puis
-- groupes de 4, 6 table des modules, 7 yl puis drapeau (0 : sans masque),
-- 8 reste ; 9 retour, 10 pointeur cache des appels C
	ajw	-9
	ldl	10
	ldnl	0
	stl	6
	ldl	6
	ldnl	@_dc_yl
	ldnl	_dc_yl
	stl	7
	ldl	6
	ldnl	@_dc_yh
	ldnl	_dc_yh
	ldl	7
	sub
	stl	5
	ldc	0
	ldl	5
	gt
	cj	..c1
	ajw	9
	ret
..c1:
-- dest = ylookup[yl] + columnofs[dc_x]
	ldl	7
	ldl	6
	ldnl	@_ylookup
	ldnlp	_ylookup
	wsub
	ldnl	0
	ldl	6
	ldnl	@_dc_x
	ldnl	_dc_x
	ldl	6
	ldnl	@_columnofs
	ldnlp	_columnofs
	wsub
	ldnl	0
	add
	stl	4
-- frac = dc_texturemid + (yl - centery) * dc_iscale
	ldl	6
	ldnl	@_dc_iscale
	ldnl	_dc_iscale
	stl	1
	ldl	7
	ldl	6
	ldnl	@_centery
	ldnl	_centery
	sub
	ldl	1
	prod
	ldl	6
	ldnl	@_dc_texturemid
	ldnl	_dc_texturemid
	add
	stl	0
	ldl	6
	ldnl	@_dc_source
	ldnl	_dc_source
	stl	2
	ldl	6
	ldnl	@_dc_colormap
	ldnl	_dc_colormap
	stl	3
-- drapeau = (frac | pas | (frac + compte * pas)) & ~(128<<16 - 1)
-- (compte <= 199 et pas < 2^23 : le produit ne deborde pas ; sinon le
-- pas met deja le drapeau)
	ldl	1
	ldl	5
	prod
	ldl	0
	add
	ldl	0
	or
	ldl	1
	or
	ldc	-8388608
	and
	stl	7
-- n = compte + 1 pixels : reste = n & 3, groupes = n >> 2
	ldl	5
	adc	1
	dup
	ldc	3
	and
	stl	8
	ldc	2
	shr
	stl	5
	ldl	5
	cj	..crem
	ldl	7
	cj	..cfast
	align
..cmask:
	ldlp	0
	adc	2
	lb
	ldc	127
	and
	ldl	2
	bsub
	lb
	ldl	3
	bsub
	lb
	ldl	4
	sb
	ldl	0
	ldl	1
	add
	stl	0
	ldlp	0
	adc	2
	lb
	ldc	127
	and
	ldl	2
	bsub
	lb
	ldl	3
	bsub
	lb
	ldl	4
	ldnlp	80
	sb
	ldl	0
	ldl	1
	add
	stl	0
	ldlp	0
	adc	2
	lb
	ldc	127
	and
	ldl	2
	bsub
	lb
	ldl	3
	bsub
	lb
	ldl	4
	ldnlp	160
	sb
	ldl	0
	ldl	1
	add
	stl	0
	ldlp	0
	adc	2
	lb
	ldc	127
	and
	ldl	2
	bsub
	lb
	ldl	3
	bsub
	lb
	ldl	4
	ldnlp	240
	sb
	ldl	0
	ldl	1
	add
	stl	0
	ldl	4
	ldnlp	320
	stl	4
	ldl	5
	adc	-1
	dup
	stl	5
	cj	..crem
	j	..cmask
	align
..cfast:
	ldlp	0
	adc	2
	lb
	ldl	2
	bsub
	lb
	ldl	3
	bsub
	lb
	ldl	4
	sb
	ldl	0
	ldl	1
	add
	stl	0
	ldlp	0
	adc	2
	lb
	ldl	2
	bsub
	lb
	ldl	3
	bsub
	lb
	ldl	4
	ldnlp	80
	sb
	ldl	0
	ldl	1
	add
	stl	0
	ldlp	0
	adc	2
	lb
	ldl	2
	bsub
	lb
	ldl	3
	bsub
	lb
	ldl	4
	ldnlp	160
	sb
	ldl	0
	ldl	1
	add
	stl	0
	ldlp	0
	adc	2
	lb
	ldl	2
	bsub
	lb
	ldl	3
	bsub
	lb
	ldl	4
	ldnlp	240
	sb
	ldl	0
	ldl	1
	add
	stl	0
	ldl	4
	ldnlp	320
	stl	4
	ldl	5
	adc	-1
	dup
	stl	5
	cj	..crem
	j	..cfast
	align
..crem:
	ldl	8
	cj	..cend
..cremtop:
	ldlp	0
	adc	2
	lb
	ldc	127
	and
	ldl	2
	bsub
	lb
	ldl	3
	bsub
	lb
	ldl	4
	sb
	ldl	4
	ldnlp	80
	stl	4
	ldl	0
	ldl	1
	add
	stl	0
	ldl	8
	adc	-1
	dup
	stl	8
	cj	..cend
	j	..cremtop
..cend:
	ajw	9
	ret
	align
.R_DrawSpan:
-- locales : 0 xfrac, 1 yfrac, 2 xstep, 3 ystep, 4 source, 5 colormap,
-- 6 dest, 7 groupes de 4, 8 ds_ytab, 9 table des modules puis indice,
-- 10 x1 puis reste ; 11 retour, 12 pointeur cache des appels C
	ajw	-11
	ldl	12
	ldnl	0
	stl	9
	ldl	9
	ldnl	@_ds_xfrac
	ldnl	_ds_xfrac
	stl	0
	ldl	9
	ldnl	@_ds_yfrac
	ldnl	_ds_yfrac
	stl	1
-- dest = ylookup[ds_y] + columnofs[ds_x1]
	ldl	9
	ldnl	@_ds_y
	ldnl	_ds_y
	ldl	9
	ldnl	@_ylookup
	ldnlp	_ylookup
	wsub
	ldnl	0
	ldl	9
	ldnl	@_ds_x1
	ldnl	_ds_x1
	stl	10
	ldl	10
	ldl	9
	ldnl	@_columnofs
	ldnlp	_columnofs
	wsub
	ldnl	0
	add
	stl	6
-- n = ds_x2 - ds_x1 + 1 pixels (aucun si n <= 0, comme la version C)
	ldl	9
	ldnl	@_ds_x2
	ldnl	_ds_x2
	ldl	10
	sub
	adc	1
	stl	7
	ldc	0
	ldl	7
	gt
	cj	..s1
	ajw	11
	ret
..s1:
	ldl	7
	dup
	ldc	3
	and
	stl	10
	ldc	2
	shr
	stl	7
	ldl	9
	ldnl	@_ds_xstep
	ldnl	_ds_xstep
	stl	2
	ldl	9
	ldnl	@_ds_ystep
	ldnl	_ds_ystep
	stl	3
	ldl	9
	ldnl	@_ds_source
	ldnl	_ds_source
	stl	4
	ldl	9
	ldnl	@_ds_colormap
	ldnl	_ds_colormap
	stl	5
	ldl	9
	ldnl	modnum
	ldnlp	..dataseg+1
	stl	8
-- ds_ytab[i] = (i & 63) << 6, rempli au premier appel
	ldl	8
	ldnl	255
	eqc	0
	cj	..sgo
	ldc	0
	stl	9
..sfill:
	ldl	9
	ldc	63
	and
	ldc	6
	shl
	ldl	9
	ldl	8
	wsub
	stnl	0
	ldl	9
	adc	1
	dup
	stl	9
	eqc	256
	cj	..sfill
..sgo:
	ldl	7
	cj	..srem
	align
..sloop:
	ldlp	1
	adc	2
	lb
	ldl	8
	wsub
	ldnl	0
	ldlp	0
	adc	2
	lb
	ldc	63
	and
	add
	ldl	4
	bsub
	lb
	ldl	5
	bsub
	lb
	ldl	6
	sb
	ldl	0
	ldl	2
	add
	stl	0
	ldl	1
	ldl	3
	add
	stl	1
	ldlp	1
	adc	2
	lb
	ldl	8
	wsub
	ldnl	0
	ldlp	0
	adc	2
	lb
	ldc	63
	and
	add
	ldl	4
	bsub
	lb
	ldl	5
	bsub
	lb
	ldl	6
	adc	1
	sb
	ldl	0
	ldl	2
	add
	stl	0
	ldl	1
	ldl	3
	add
	stl	1
	ldlp	1
	adc	2
	lb
	ldl	8
	wsub
	ldnl	0
	ldlp	0
	adc	2
	lb
	ldc	63
	and
	add
	ldl	4
	bsub
	lb
	ldl	5
	bsub
	lb
	ldl	6
	adc	2
	sb
	ldl	0
	ldl	2
	add
	stl	0
	ldl	1
	ldl	3
	add
	stl	1
	ldlp	1
	adc	2
	lb
	ldl	8
	wsub
	ldnl	0
	ldlp	0
	adc	2
	lb
	ldc	63
	and
	add
	ldl	4
	bsub
	lb
	ldl	5
	bsub
	lb
	ldl	6
	adc	3
	sb
	ldl	0
	ldl	2
	add
	stl	0
	ldl	1
	ldl	3
	add
	stl	1
	ldl	6
	adc	4
	stl	6
	ldl	7
	adc	-1
	dup
	stl	7
	cj	..srem
	j	..sloop
	align
..srem:
	ldl	10
	cj	..send
..sremtop:
	ldlp	1
	adc	2
	lb
	ldl	8
	wsub
	ldnl	0
	ldlp	0
	adc	2
	lb
	ldc	63
	and
	add
	ldl	4
	bsub
	lb
	ldl	5
	bsub
	lb
	ldl	6
	sb
	ldl	6
	adc	1
	stl	6
	ldl	0
	ldl	2
	add
	stl	0
	ldl	1
	ldl	3
	add
	stl	1
	ldl	10
	adc	-1
	dup
	stl	10
	cj	..send
	j	..sremtop
..send:
	ajw	11
	ret
	align
.R_DrawFuzzColumn:
-- locales : 0 dest, 1 fuzzpos, 2 fuzzoffset, 3 colormaps + 6*256,
-- 4 yh, compte puis pixels, 5 table des modules, 6 yl ;
-- 7 retour, 8 pointeur cache des appels C
	ajw	-7
	ldl	8
	ldnl	0
	stl	5
-- if (!dc_yl) dc_yl = 1
	ldl	5
	ldnl	@_dc_yl
	ldnl	_dc_yl
	stl	6
	ldl	6
	cj	..fy0
	j	..fy1
..fy0:
	ldc	1
	stl	6
	ldc	1
	ldl	5
	ldnl	@_dc_yl
	stnl	_dc_yl
..fy1:
-- if (dc_yh == viewheight-1) dc_yh = viewheight-2
	ldl	5
	ldnl	@_viewheight
	ldnl	_viewheight
	adc	-1
	ldl	5
	ldnl	@_dc_yh
	ldnl	_dc_yh
	stl	4
	ldl	4
	diff
	cj	..fyh
	j	..fyok
..fyh:
	ldl	4
	adc	-1
	stl	4
	ldl	4
	ldl	5
	ldnl	@_dc_yh
	stnl	_dc_yh
..fyok:
	ldl	4
	ldl	6
	sub
	stl	4
	ldc	0
	ldl	4
	gt
	cj	..fgo
	ajw	7
	ret
..fgo:
-- dest = ylookup[dc_yl] + columnofs[dc_x]
	ldl	6
	ldl	5
	ldnl	@_ylookup
	ldnlp	_ylookup
	wsub
	ldnl	0
	ldl	5
	ldnl	@_dc_x
	ldnl	_dc_x
	ldl	5
	ldnl	@_columnofs
	ldnlp	_columnofs
	wsub
	ldnl	0
	add
	stl	0
-- fuzzpos = ((unsigned) dc_x * 7 + (unsigned) framecount) % 50 (ldiv : reste)
	ldc	0
	ldl	5
	ldnl	@_dc_x
	ldnl	_dc_x
	ldc	7
	prod
	ldl	5
	ldnl	@_framecount
	ldnl	_framecount
	add
	ldc	50
	ldiv
	rev
	stl	1
	ldl	5
	ldnl	@_colormaps
	ldnl	_colormaps
	ldnlp	384
	stl	3
	ldl	5
	ldnl	@_fuzzoffset
	ldnlp	_fuzzoffset
	stl	2
	ldl	4
	adc	1
	stl	4
	align
..floop:
	ldl	1
	ldl	2
	wsub
	ldnl	0
	ldl	0
	bsub
	lb
	ldl	3
	bsub
	lb
	ldl	0
	sb
	ldl	0
	ldnlp	80
	stl	0
	ldl	1
	adc	1
	dup
	stl	1
	eqc	50
	cj	..fnz
	ldc	0
	stl	1
..fnz:
	ldl	4
	adc	-1
	dup
	stl	4
	cj	..fend
	j	..floop
..fend:
	ldl	1
	ldl	5
	ldnl	@_fuzzpos
	stnl	_fuzzpos
	ajw	7
	ret
	align
.FixedMul:
-- a = 4, b = 5 apres ajw -2 ; locales 0 |a|, 1 |b|
-- |a| * |b| >> 16 par lmul et lshr ; resultat negatif : + 65535 avant le
-- decalage, puis 0 - r (diff : pas de drapeau d'erreur), comme m_fixed.c
	ajw	-2
	ldl	4
	stl	0
	ldc	0
	ldl	4
	gt
	cj	..m1
	ldc	0
	ldl	4
	diff
	stl	0
..m1:
	ldl	5
	stl	1
	ldc	0
	ldl	5
	gt
	cj	..m2
	ldc	0
	ldl	5
	diff
	stl	1
..m2:
	ldc	0
	ldl	4
	ldl	5
	xor
	gt
	cj	..mpos
	ldc	65535
	ldl	1
	ldl	0
	lmul
	ldc	16
	lshr
	ldc	0
	rev
	diff
	ajw	2
	ret
..mpos:
	ldc	0
	ldl	1
	ldl	0
	lmul
	ldc	16
	lshr
	ajw	2
	ret
-- Data Initialization
	data	..dataseg 0
	global	_R_DrawColumn
	data	_R_DrawColumn 257
	global	_R_DrawSpan
	data	_R_DrawSpan 1
	global	_R_DrawFuzzColumn
	data	_R_DrawFuzzColumn 1
	global	_FixedMul
	data	_FixedMul 1
	align
	init
	ajw	-2
	ldl	3
	ldnl	0
	ldnl	modnum
	stl	1
	ldl	1
	ldnlp	..dataseg
	stl	0
	ldl	4
	cj	..45
	j	..46
..45: -- 1 refs
	ldc	.R_DrawSpan-2
	ldpi
	ldl	0
	stnl	257
	ldc	.R_DrawColumn-2
	ldpi
	ldl	0
	stnl	0
	ldc	.R_DrawFuzzColumn-2
	ldpi
	ldl	0
	stnl	258
	ldc	.FixedMul-2
	ldpi
	ldl	0
	stnl	259
..46: -- 1 refs
	ajw	2
	ret
	data	.MaxData 0
	align
.ModEnd:
