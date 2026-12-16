# deux hotes dans le meme reseau, liens a renumeroter (limite connue)
# chaine USER1 - 0 = 1 - USER2
PROCESSOR 0 10000
PROCESSOR 1 10002
PROCESSOR 2 0
PROCESSOR 3 1
LINK 10000 0, 0 1
LINK 0 0, 1 1
LINK 0 3, 1 3
LINK 1 2, 10002 0
