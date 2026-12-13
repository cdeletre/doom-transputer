# Chaine de 3 processeurs derriere l hote
# ecrit pour ncmcfg (format des fichiers .dsc Parsytec)
PROCESSOR 0 10000
PROCESSOR 1 0
PROCESSOR 2 1
PROCESSOR 3 2
LINK 10000 2, 0 0
LINK 0 2, 1 0
LINK 1 2, 2 0
