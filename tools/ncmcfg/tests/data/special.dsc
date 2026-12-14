# Topologie de test avec deux processeurs logiques speciaux (1200, 1300)
# ecrite pour ncmcfg, distincte des fichiers de Duncan
PROCESSOR 0 10000
PROCESSOR 1 0
PROCESSOR 2 1
PROCESSOR 3 1200
PROCESSOR 4 1300
LINK 10000 0, 0 0
LINK 0 2, 1 0
LINK 0 3, 1200 0
LINK 1 3, 1300 1
LINK 1200 2, 1300 0
