# Topologie de test de pspy : 3 noeuds en boucle et un special
# liens deja compatibles (pas de renumerotation)
PROCESSOR 0 10000
PROCESSOR 1 0
PROCESSOR 2 1
PROCESSOR 3 2
PROCESSOR 4 1100
LINK 10000 0, 0 0
LINK 0 2, 1 0
LINK 0 1, 2 1
LINK 1 2, 2 0
LINK 1 3, 1100 1
LINK 2 2, 1100 0
