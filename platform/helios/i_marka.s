-- i_marka.s -- I_MarkGroups (i_video.c) ecrit a la main pour Helios C 2.08
-- (T800), avec -DDOOM_ASM. Meme resultat que la version C de i_video.c.
-- I_MarkGroups (p, n) : indice du premier des n groupes de 16 octets a
-- partir de p (aligne sur 4) qui contient un octet HOLEMARK (247), ou n.
-- Quatre mots par tour ; un mot w contient 247 si t = w ^ #F7F7F7F7 a un
-- octet nul : (t - #01010101) & ~t & #80808080 non nul.
-- - Fonction feuille, petite pile : pas de controle de pile.
-- - Pas d'en-tete de nom (#60f360f3).
-- Squelette du module : celui de p_sighta.s.
-- DOOM : id Software, GPL v2.
	align
	module	-1
.ModStart:
	word	#60f160f1
	word	.ModEnd-.ModStart
	blkb	31,"i_marka.s" byte 0
	word	modnum
	word	1
	word	.MaxData
	init
	align
.I_MarkGroups:
-- locales : 0 fin, 1 #F7F7F7F7, 2 #01010101, 3 #80808080 ; 4 retour,
-- 5 pointeur cache, 6 p (curseur), 7 n
	ajw	-4
	ldl	7
	ldc	4
	shl
	ldl	6
	bsub
	stl	0
	ldc	-134744073
	stl	1
	ldc	16843009
	stl	2
	ldc	-2139062144
	stl	3
..mg1:
	ldl	0
	ldl	6
	gt
	cj	..mg9
	ldl	6
	ldnl	0
	ldl	1
	xor
	dup
	not
	rev
	ldl	2
	diff
	and
	ldl	3
	and
	eqc	0
	cj	..mg9
	ldl	6
	ldnl	1
	ldl	1
	xor
	dup
	not
	rev
	ldl	2
	diff
	and
	ldl	3
	and
	eqc	0
	cj	..mg9
	ldl	6
	ldnl	2
	ldl	1
	xor
	dup
	not
	rev
	ldl	2
	diff
	and
	ldl	3
	and
	eqc	0
	cj	..mg9
	ldl	6
	ldnl	3
	ldl	1
	xor
	dup
	not
	rev
	ldl	2
	diff
	and
	ldl	3
	and
	eqc	0
	cj	..mg9
	ldl	6
	ldnlp	4
	stl	6
	j	..mg1
..mg9:
-- n - (fin - p) / 16
	ldl	7
	ldl	0
	ldl	6
	diff
	ldc	4
	shr
	diff
	ajw	4
	ret
-- Data Initialization
	data	..dataseg 0
	global	_I_MarkGroups
	data	_I_MarkGroups 1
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
	cj	..50
	j	..51
..50: -- 1 refs
	ldc	.I_MarkGroups-2
	ldpi
	ldl	0
	stnl	0
..51: -- 1 refs
	ajw	2
	ret
	data	.MaxData 0
	align
.ModEnd:
