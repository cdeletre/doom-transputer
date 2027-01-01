-- p_sighta.s -- P_DivlineSide, P_CrossSubsector et P_CrossBSPNode (p_sight.c)
-- ecrits a la main pour Helios C 2.08 (T800), avec -DDOOM_ASM.
-- Memes resultats que les versions C de p_sight.c, au bit pres ; la fin du
-- traitement d'une ligne croisee reste en C (P_SightCrossLine).
-- - Les trois fonctions s'appellent directement, sans passer par le module.
-- - Le pointeur cache {table des modules, limite de pile} des appels C est
--   transmis tel quel ; seul P_CrossBSPNode (recursive) controle la pile.
-- - P_CrossSubsector calcule strace.dx>>16 et strace.dy>>16 une fois, et le
--   cote des sommets en ligne (cas strace.dx ou dy nul : P_DivlineSide).
-- - children[] et subsector_t se lisent par mots entiers (petit-boutiste).
-- Squelette du module : c -S d'un fichier qui ne contient que ces fonctions.
-- DOOM : id Software, GPL v2.
	align
	module	-1
.ModStart:
	word	#60f160f1
	word	.ModEnd-.ModStart
	blkb	31,"p_sighta.s" byte 0
	word	modnum
	word	1
	word	.MaxData
	init
	align
..17: -- 1 refs
	word #60f360f3,.P_DivlineSide byte "P_DivlineSide",0 align
.P_DivlineSide:
-- ecrit a la main : arguments x = 4, y = 5, node = 6 apres ajw -2
	ajw	-2
	ldl	6
	ldnl	2
	cj	..dlsdx0
	ldl	6
	ldnl	3
	cj	..dlsdy0
	ldl	4
	ldl	6
	ldnl	0
	diff
	xdble
	ldc	16
	lshr
	stl	0
	ldl	6
	ldnl	3
	xdble
	ldc	16
	lshr
	ldl	0
	prod
	stl	0
	ldl	5
	ldl	6
	ldnl	1
	diff
	xdble
	ldc	16
	lshr
	stl	1
	ldl	6
	ldnl	2
	xdble
	ldc	16
	lshr
	ldl	1
	prod
	stl	1
	ldl	0
	ldl	1
	gt
	cj	..dlsge
	ldc	0
	ajw	2
	ret
..dlsge:
	ldl	0
	ldl	1
	diff
	cj	..dls2
	ldc	1
	ajw	2
	ret
..dls2:
	ldc	2
	ajw	2
	ret
..dlsdx0:
	ldl	4
	ldl	6
	ldnl	0
	diff
	cj	..dls2
	ldl	4
	ldl	6
	ldnl	0
	gt
	cj	..dlsxle
	ldc	0
	ldl	6
	ldnl	3
	gt
	ajw	2
	ret
..dlsxle:
	ldl	6
	ldnl	3
	ldc	0
	gt
	ajw	2
	ret
..dlsdy0:
	ldl	4
	ldl	6
	ldnl	1
	diff
	cj	..dls2
	ldl	5
	ldl	6
	ldnl	1
	gt
	cj	..dlsyle
	ldl	6
	ldnl	2
	ldc	0
	gt
	ajw	2
	ret
..dlsyle:
	ldc	0
	ldl	6
	ldnl	2
	gt
	ajw	2
	ret
	align
..32: -- 1 refs
	word #60f360f3,.P_CrossSubsector byte "P_CrossSubsector",0 align
.P_CrossSubsector:
-- apres ajw -11 : H (pointeur {modtab, limite}) = 12, num = 13
-- 0 et 1 temporaires, 2 seg, 3 count, 4 validcount, 5 &strace,
-- 6 strace.dx>>16, 7 strace.dy>>16, 8 line, 9 cote du premier sommet, 10 modtab
	ajw	-11
	ldl	12
	ldnl	0
	stl	10
-- RANGECHECK
	ldl	10
	ldnl	@_numsubsectors
	ldnl	_numsubsectors
	ldl	13
	gt
	eqc	0
	cj	..csok
	ldl	10
	ldnl	@_numsubsectors
	ldnl	_numsubsectors
	stl	0
	ldl	13
	ldc	..34-2
	ldpi
	ldl	12
	call	.I_Error
..csok:
-- sub = &subsectors[num] ; mot 1 : numlines (bas), firstline (haut)
	ldl	10
	ldnl	@_subsectors
	ldnl	_subsectors
	ldl	13
	ldc	8
	prod
	add
	ldnl	1
	stl	1
	ldl	1
	ldc	65535
	and
	ldc	32768
	xword
	stl	3
	ldl	1
	ldc	16
	shr
	ldc	32768
	xword
	ldc	32
	prod
	ldl	10
	ldnl	@_segs
	ldnl	_segs
	add
	stl	2
	ldl	10
	ldnl	@_validcount
	ldnl	_validcount
	stl	4
	ldl	10
	ldnl	@_strace
	ldnlp	_strace
	stl	5
-- strace.dx ou strace.dy nul : cas particuliers de P_DivlineSide
	ldl	5
	ldnl	2
	cj	..cslent
	ldl	5
	ldnl	3
	cj	..cslent
	ldl	5
	ldnl	2
	xdble
	ldc	16
	lshr
	stl	6
	ldl	5
	ldnl	3
	xdble
	ldc	16
	lshr
	stl	7
-- boucle rapide : cote = (droite > gauche) - (gauche > droite),
-- 1, 0, -1 pour les cotes 1, 2, 0 de P_DivlineSide
..csboucle:
	ldl	3
	cj	..csvrai
	ldl	2
	ldnl	5
	stl	8
	ldl	8
	ldnl	14
	ldl	4
	diff
	cj	..cssuite
	ldl	4
	ldl	8
	stnl	14
-- premier sommet
	ldl	8
	ldnl	0
	stl	0
	ldl	0
	ldnl	0
	ldl	5
	ldnl	0
	diff
	xdble
	ldc	16
	lshr
	ldl	7
	prod
	stl	1
	ldl	0
	ldnl	1
	ldl	5
	ldnl	1
	diff
	xdble
	ldc	16
	lshr
	ldl	6
	prod
	stl	0
	ldl	0
	ldl	1
	gt
	ldl	1
	ldl	0
	gt
	diff
	stl	9
-- second sommet
	ldl	8
	ldnl	1
	stl	0
	ldl	0
	ldnl	0
	ldl	5
	ldnl	0
	diff
	xdble
	ldc	16
	lshr
	ldl	7
	prod
	stl	1
	ldl	0
	ldnl	1
	ldl	5
	ldnl	1
	diff
	xdble
	ldc	16
	lshr
	ldl	6
	prod
	stl	0
	ldl	0
	ldl	1
	gt
	ldl	1
	ldl	0
	gt
	diff
	ldl	9
	diff
	cj	..cssuite
	ldl	2
	ldl	12
	call	.P_SightCrossLine
	cj	..csfaux
..cssuite:
	ldl	2
	adc	32
	stl	2
	ldl	3
	adc	-1
	stl	3
	j	..csboucle
-- boucle lente, P_DivlineSide appelee pour chaque sommet
..cslent:
	ldl	3
	cj	..csvrai
	ldl	2
	ldnl	5
	stl	8
	ldl	8
	ldnl	14
	ldl	4
	diff
	cj	..cssuite2
	ldl	4
	ldl	8
	stnl	14
	ldl	5
	stl	0
	ldl	8
	ldnl	0
	stl	1
	ldl	1
	ldnl	1
	ldl	1
	ldnl	0
	ldl	12
	call	.P_DivlineSide
	stl	9
	ldl	5
	stl	0
	ldl	8
	ldnl	1
	stl	1
	ldl	1
	ldnl	1
	ldl	1
	ldnl	0
	ldl	12
	call	.P_DivlineSide
	ldl	9
	diff
	cj	..cssuite2
	ldl	2
	ldl	12
	call	.P_SightCrossLine
	cj	..csfaux
..cssuite2:
	ldl	2
	adc	32
	stl	2
	ldl	3
	adc	-1
	stl	3
	j	..cslent
..csvrai:
	ldc	1
	ajw	11
	ret
..csfaux:
	ldc	0
	ajw	11
	ret
-- Literals
	align
..34: -- 1 refs
	byte	"P_CrossSubsector: ss %i with numss = %i"
	byte	0
	align
	align
..47: -- 1 refs
	word #60f360f3,.P_CrossBSPNode byte "P_CrossBSPNode",0 align
.P_CrossBSPNode:
-- seul controle de pile du module (fonction recursive)
	ldl	1
	ldnl	1
	ldlp	-69
	gt
	cj	..bsok
	ldc	..47-2
	ldpi
	ldl	1
	call	._stack_error
..bsok:
-- apres ajw -3 : H = 4, bspnum = 5 ; 0 temporaire, 1 bsp, 2 side
	ajw	-3
	ldl	5
	ldc	32768
	and
	cj	..bsnoeud
	ldl	5
	eqc	-1
	cj	..bs1
	ldc	0
	ldl	4
	call	.P_CrossSubsector
	ajw	3
	ret
..bs1:
	ldl	5
	ldc	-32769
	and
	ldl	4
	call	.P_CrossSubsector
	ajw	3
	ret
..bsnoeud:
	ldl	4
	ldnl	0
	ldnl	@_nodes
	ldnl	_nodes
	ldl	5
	ldc	52
	prod
	add
	stl	1
-- side = P_DivlineSide (strace.x, strace.y, bsp) ; 2 devient 0 : side & 1
	ldl	1
	stl	0
	ldl	4
	ldnl	0
	ldnl	@_strace
	ldnlp	_strace
	stl	2
	ldl	2
	ldnl	1
	ldl	2
	ldnl	0
	ldl	4
	call	.P_DivlineSide
	ldc	1
	and
	stl	2
-- children[side] : demi-mot du mot 12 (petit-boutiste)
	ldl	1
	ldnl	12
	ldl	2
	ldc	4
	shl
	shr
	ldc	65535
	and
	ldl	4
	call	.P_CrossBSPNode
	cj	..bsfaux
	ldl	1
	stl	0
	ldl	4
	ldnl	0
	ldnl	@_t2y
	ldnl	_t2y
	ldl	4
	ldnl	0
	ldnl	@_t2x
	ldnl	_t2x
	ldl	4
	call	.P_DivlineSide
	ldl	2
	diff
	cj	..bsvrai
	ldl	1
	ldnl	12
	ldl	2
	ldc	1
	xor
	ldc	4
	shl
	shr
	ldc	65535
	and
	ldl	4
	call	.P_CrossBSPNode
	ajw	3
	ret
..bsvrai:
	ldc	1
	ajw	3
	ret
..bsfaux:
	ldc	0
	ajw	3
	ret
-- Stubs
	align
._stack_error:
	ldl	1
	ldnl	0
	ldnl	@__stack_error
	ldnl	__stack_error
	gcall
	align
.I_Error:
	ldl	1
	ldnl	0
	ldnl	@_I_Error
	ldnl	_I_Error
	gcall
	align
.P_SightCrossLine:
	ldl	1
	ldnl	0
	ldnl	@_P_SightCrossLine
	ldnl	_P_SightCrossLine
	gcall
-- Data Initialization
	data	..dataseg 0
	global	_P_DivlineSide
	data	_P_DivlineSide 1
	global	_P_CrossSubsector
	data	_P_CrossSubsector 1
	global	_P_CrossBSPNode
	data	_P_CrossBSPNode 1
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
	ldc	.P_CrossBSPNode-2
	ldpi
	ldl	0
	stnl	2
	ldc	.P_CrossSubsector-2
	ldpi
	ldl	0
	stnl	1
	ldc	.P_DivlineSide-2
	ldpi
	ldl	0
	stnl	0
..51: -- 1 refs
	ajw	2
	ret
	data	.MaxData 0
	align
.ModEnd:
