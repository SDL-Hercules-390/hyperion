*
* TRAP2 and TRAP4
*
* The DUCT is at 7000, the trap control block at 7100 and the trap save
* area at 7200; the trap program is at 400. The primary and home spaces
* are real storage, unless a test case says otherwise.
*

*Testcase trap-01-basic, TRAP4 in the 64-bit mode
*
* The addressing mode stays 64-bit, and only bits 33-63 of the second-
* operand address are stored.
*
sysclear
archmode z
r 1A0=00000001800000000000000000000200 # z/Arch restart PSW
r 1D0=0002000180000000000000000000DEAD # z/Arch pgm new PSW
r 200=EB110320002F   #          LCTLG C1,C1,ASCE       primary: real space
r 206=EBDD0320002F   #          LCTLG C13,C13,ASCE     home: real space
r 20C=EB220328002F   #          LCTLG C2,C2,DUCTO
r 212=A52D0001       #          LLIHL R2,1             R2 = 1_00000000
r 216=A55E8000       #          LLILH R5,X'8000'
r 21A=A55B1234       #          OILL  R5,X'1234'       R5 = 80001234
r 21E=B2B20300       #          LPSWE DAT64
r 228=B2FF5000       # NEXT     TRAP4 0(R5)
r 22C=B2B20310       #          LPSWE WAIT
r 400=41302000       # TRAPPGM  LA    R3,0(,R2)
r 404=B2B20310       #          LPSWE WAIT
r 300=04000001800000000000000000000228 # DAT64    PSW: DAT, 64-bit, NEXT
r 310=00020001800000000000000000000000 # WAIT
r 320=0000000000000020 # ASCE: real space
r 328=0000000000007000 # DUCT origin
r 702C=00007101 # DUCT word 11: TCB address, TRAP enabled
r 7100=00040000 # TCB: P = 1, R = 0
r 710C=00007200 # trap save area
r 7114=00000400 # trap program
runtest 1
gpr
*Gpr 3 0000000100000000
*Gpr 15 0000000000007100
*Compare
r 7200.10
*Want "Flags, operand address, AR 15" 40040000 00000000 00001234 00000000
r 7218.8
*Want "Instruction address" 00000000 0000022C
*Done

*Testcase trap-01-basic, PSW control zero in the 64-bit mode
*
* The special-operation exception comes before the access exceptions
* for the trap save area (figure 10-111), here a protection exception.
*
sysclear
archmode z
r 1A0=00000001800000000000000000000200 # z/Arch restart PSW
r 1D0=0002000180000000000000000000DEAD # z/Arch pgm new PSW
r 200=EB110320002F   #          LCTLG C1,C1,ASCE
r 206=EBDD0320002F   #          LCTLG C13,C13,ASCE
r 20C=EB220328002F   #          LCTLG C2,C2,DUCTO
r 212=A7290090       #          LGHI  R2,X'90'         storage key 9
r 216=A5AF7000       #          LLILL R10,X'7000'
r 21A=B22B002A       #          SSKE  R2,R10
r 21E=B2B20300       #          LPSWE KEY8
r 228=01FF           # NEXT     TRAP2
r 22A=B2B20310       #          LPSWE WAIT
r 400=B2B20310       # TRAPPGM  LPSWE WAIT
r 300=04800001800000000000000000000228 # KEY8     PSW: DAT, key 8, 64-bit, NEXT
r 310=00020001800000000000000000000000 # WAIT
r 320=0000000000000020
r 328=0000000000007000
r 702C=00007101
r 7100=00000000 # TCB: P = 0, R = 0
r 710C=00007200
r 7114=00000400
*Program 13
runtest 1
*Done

*Testcase trap-01-basic, trap save area across a page boundary
*
* The home space has pages 7000 -> 7000, 8000 -> 9000 and 9000 -> B000.
* The save area is at 8F80, so general registers 12-15 go to B000.
*
sysclear
archmode z
r 1A0=00000001800000000000000000000200 # z/Arch restart PSW
r 1D0=0002000180000000000000000000DEAD # z/Arch pgm new PSW
r 200=EB110320002F   #          LCTLG C1,C1,ASCE
r 206=EBDD0330002F   #          LCTLG C13,C13,HOMEASCE
r 20C=EB220328002F   #          LCTLG C2,C2,DUCTO
r 212=A7C91212       #          LGHI  R12,X'1212'
r 216=A7D91313       #          LGHI  R13,X'1313'
r 21A=A7E91414       #          LGHI  R14,X'1414'
r 21E=A7F91515       #          LGHI  R15,X'1515'
r 222=B2B20300       #          LPSWE DAT64
r 228=01FF           # NEXT     TRAP2
r 22A=B2B20310       #          LPSWE WAIT
r 400=B2B20310       # TRAPPGM  LPSWE WAIT
r 300=04000001800000000000000000000228
r 310=00020001800000000000000000000000
r 320=0000000000000020
r 328=0000000000007000
r 330=0000000000010000 # home ASCE: segment table at 10000
r 10000=0000000000011000 # segment table entry
r 11038=0000000000007000 # page 7000 is 7000
r 11040=0000000000009000 # page 8000 is 9000
r 11048=000000000000B000 # page 9000 is B000
r 702C=00007101
r 7100=00060000 # TCB: P = 1, R = 1
r 710C=00008F80 # trap save area, home virtual
r 7114=00000400
runtest 1
*Compare
r 9F80.8
*Want "Flags" 00020000 00000000
r B000.10
*Want "General registers 12-13" 00000000 00001212 00000000 00001313
r B010.10
*Want "General registers 14-15" 00000000 00001414 00000000 00001515
*Done

*Testcase trap-01-basic, DUCT in the prefix area
*
* The DUCT origin is a real address: with prefix 20000, real 1000 is
* absolute 21000.
*
sysclear
archmode z
r 1A0=00000001800000000000000000002000 # z/Arch restart PSW
r 201D0=0002000180000000000000000000DEAD # z/Arch pgm new PSW after SPX
r 2000=A59F2000      #          LLILL R9,X'2000'
r 2004=EB119100002F  #          LCTLG C1,C1,ASCE
r 200A=EBDD9100002F  #          LCTLG C13,C13,ASCE
r 2010=EB229108002F  #          LCTLG C2,C2,DUCTO
r 2016=B2109110      #          SPX   PREFIX
r 201A=B2B29120      #          LPSWE DAT64
r 2040=01FF          # NEXT     TRAP2
r 2042=B2B29130      #          LPSWE WAIT
r 2400=A7390001      # TRAPPGM  LGHI  R3,1
r 2404=B2B29130      #          LPSWE WAIT
r 2100=0000000000000020 # ASCE: real space
r 2108=0000000000001000 # DUCT origin, real
r 2110=00020000 # prefix
r 2120=04000001800000000000000000002040 # DAT64
r 2130=00020001800000000000000000000000 # WAIT
r 2102C=00007101 # DUCT word 11 at absolute 21000 + 44
r 7100=00040000
r 710C=00007200
r 7114=00002400
runtest 1
gpr
*Gpr 3 0000000000000001
*Done

*Testcase trap-01-basic, TRAP2 as the target of EXECUTE in the 31-bit mode
*
sysclear
archmode z
r 1A0=00000001800000000000000000000200 # z/Arch restart PSW
r 1D0=0002000180000000000000000000DEAD # z/Arch pgm new PSW
r 200=EB110320002F   #          LCTLG C1,C1,ASCE
r 206=EBDD0320002F   #          LCTLG C13,C13,ASCE
r 20C=EB220328002F   #          LCTLG C2,C2,DUCTO
r 212=B2B20300       #          LPSWE DAT31
r 228=44000230       # NEXT     EX    0,TARGET
r 22C=B2B20310       #          LPSWE WAIT
r 230=01FF           # TARGET   TRAP2
r 400=B2B20310       # TRAPPGM  LPSWE WAIT
r 300=04000000800000000000000000000228 # DAT31    PSW: DAT, 31-bit, NEXT
r 310=00020001800000000000000000000000
r 320=0000000000000020
r 328=0000000000007000
r 702C=00007101
r 7100=00000000 # TCB: P = 0, R = 0
r 710C=00007200
r 7114=00000400
runtest 1
gpr
*Gpr 15 0000000000007100
*Compare
r 7200.4
*Want "Flags: execute, ILC 2" 80040000
r 7214.4
*Want "PSW bits 32-63" 8000022C
r 7218.8
*Want "PSW bytes 24-31" 00000000 00000000
*Done

*Testcase trap-01-basic, constrained transaction in the real mode
*
* The special-operation exception (7.B) comes before the restricted-
* instruction abort (7.D).
*
sysclear
archmode z
r 1A0=00000001800000000000000000000200 # z/Arch restart PSW
r 1D0=0002000180000000000000000000DEAD # z/Arch pgm new PSW
r 200=EB000330002F   #          LCTLG C0,C0,CR0        transactions allowed
r 206=E5610000FF00   #          TBEGINC 0,X'FF00'
r 20C=01FF           #          TRAP2
r 20E=B2F80000       #          TEND
r 212=B2B20310       #          LPSWE WAIT
r 310=00020001800000000000000000000000 # WAIT
r 330=0080000000000000 # CR0: transactional-execution control
*Program 13
runtest 1
*Compare
r 8C.4
*Want "Interruption code" 00020213
*Done

*Testcase trap-01-basic, trace exception before the trap control block
*
* The branch trace entry at 6FFC would take the next entry address into
* another 4K block; the trap control block is outside main storage. The
* trace-table exception (8.A) comes before the access exception (8.B.1).
*
sysclear
archmode z
r 1A0=00000001800000000000000000000200 # z/Arch restart PSW
r 1D0=0002000180000000000000000000DEAD # z/Arch pgm new PSW
r 200=EB110320002F   #          LCTLG C1,C1,ASCE
r 206=EBDD0320002F   #          LCTLG C13,C13,ASCE
r 20C=EB220328002F   #          LCTLG C2,C2,DUCTO
r 212=EBCC0338002F   #          LCTLG C12,C12,CR12     branch trace at 6FFC
r 218=B2B20300       #          LPSWE DAT64
r 228=01FF           # NEXT     TRAP2
r 22A=B2B20310       #          LPSWE WAIT
r 300=04000001800000000000000000000228 # DAT64
r 310=00020001800000000000000000000000 # WAIT
r 320=0000000000000020 # ASCE: real space
r 328=0000000000007000 # DUCT origin
r 338=8000000000006FFC # CR12: branch trace, entry address 6FFC
r 702C=7FFFFF01 # DUCT word 11: TCB outside main storage, TRAP enabled
ostailor null
*Program 16
runtest 1
*Compare
r 8C.4
*Want "Interruption code" 00020016
*Done
ostailor default

*Testcase trap-01-basic, branch trace entry
*
sysclear
archmode z
r 1A0=00000001800000000000000000000200 # z/Arch restart PSW
r 1D0=0002000180000000000000000000DEAD # z/Arch pgm new PSW
r 200=EB110320002F   #          LCTLG C1,C1,ASCE
r 206=EBDD0320002F   #          LCTLG C13,C13,ASCE
r 20C=EB220328002F   #          LCTLG C2,C2,DUCTO
r 212=EBCC0338002F   #          LCTLG C12,C12,CR12     branch trace at 6000
r 218=B2B20300       #          LPSWE DAT64
r 228=01FF           # NEXT     TRAP2
r 22A=B2B20310       #          LPSWE WAIT
r 400=EBCC05000025   # TRAPPGM  STCTG C12,C12,X'500'
r 406=B2B20310       #          LPSWE WAIT
r 300=04000001800000000000000000000228 # DAT64
r 310=00020001800000000000000000000000 # WAIT
r 320=0000000000000020
r 328=0000000000007000
r 338=8000000000006000 # CR12: branch trace, entry address 6000
r 702C=00007101
r 7100=00040000
r 710C=00007200
r 7114=00000400
runtest 1
*Compare
r 6000.4
*Want "Trace entry" 80000400
r 500.8
*Want "Control register 12" 80000000 00006004
*Done
