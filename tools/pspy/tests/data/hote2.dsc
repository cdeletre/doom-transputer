# Topologie de test de pspy : seul l'hote de l'entree 2 (10002), pas de 10000
# La comparaison avec /u 1 (par defaut) doit signaler l'entree absente.
PROCESSOR 0 10002
PROCESSOR 1 0
PROCESSOR 2 1
PROCESSOR 3 2
PROCESSOR 4 1100
LINK 10002 0, 0 0
LINK 0 2, 1 0
LINK 0 1, 2 1
LINK 1 2, 2 0
LINK 1 3, 1100 1
LINK 2 2, 1100 0
