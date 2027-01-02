*
* PERFORM LOCKED OPERATION: a fault must not leave a part of the stores
*

*Testcase plo-03-faults, function codes 26-37 and 50-61
*
* Every comparison is equal, and the operands are in four pages. Each
* function is done once for each operand, with only that operand in a
* page that can be fetched but not stored (other storage key): it must
* give a protection exception, and no operand may be changed. Then it is
* done without protected pages, and all the operands must be stored.
*
*   5000  program interruption code of the last PLO
*   5010  function code and protected operand being tested, 0 = all OK
*   5100  copy of the parameter list
*   6000  parameter list
*   8000, 9000, A000, B000  operands
*
sysclear
archmode z
r 1A0=00000001800000000000000000000200 # z/Arch restart PSW
r 1D0=008000018000000000000000000002B2 # z/Arch pgm new PSW, key 8
r 200=A5AF5000       #          LLILL R10,X'5000'     work area
r 204=A59F6000       #          LLILL R9,X'6000'      parameter list
r 208=A58F8000       #          LLILL R8,X'8000'      first operand
r 20C=A7290080       #          LGHI  R2,X'80'        storage key 8
r 210=A7390090       #          LGHI  R3,X'90'        storage key 9
r 214=B22B002A       #          SSKE  R2,R10
r 218=B22B0029       #          SSKE  R2,R9
r 21C=41D00800       #          LA    R13,CASES
r 220=A7C90018       #          LGHI  R12,number of cases
r 224=B2B20700       #          LPSWE KEY8
r 228=E3B0D0010090   # CASE     LLGC  R11,1(,R13)     number of operands
r 22E=D200A010D000   # ROUND    MVC   X'5010'(1),0(R13) function code
r 234=42B0A011       #          STC   R11,X'5011'     protected operand
r 238=D7FF90009000   #          XC    0(256,R9),0(R9)
r 23E=D77F91009100   #          XC    256(128,R9),256(R9)
r 244=B9040068       #          LGR   R6,R8
r 248=B904007D       #          LGR   R7,R13
r 24C=A7A90004       #          LGHI  R10,4
r 250=B22B0026       # SETUP    SSKE  R2,R6           key 8
r 254=D71F60006000   #          XC    0(32,R6),0(R6)
r 25A=E34070020091   #          LLGH  R4,2(,R7)
r 260=E36490000024   #          STG   R6,0(R4,R9)     address of operand
r 266=E340700A0091   #          LLGH  R4,10(,R7)
r 26C=41449000       #          LA    R4,0(R4,R9)
r 270=92FF4000       #          MVI   0(R4),X'FF'     value to be stored
r 274=41707002       #          LA    R7,2(,R7)
r 278=A76B1000       #          AGHI  R6,4096
r 27C=A7A6FFEA       #          BRCT  R10,SETUP
r 280=A5AF5000       #          LLILL R10,X'5000'
r 284=D2FFA1009000   #          MVC   256(256,R10),0(R9)
r 28A=D27FA2009100   #          MVC   512(128,R10),256(R9)
r 290=EB5B000C000D   #          SLLG  R5,R11,12
r 296=B9080058       #          AGR   R5,R8
r 29A=B22B0035       #          SSKE  R3,R5           protect one operand, or none
r 29E=9200A000       #          MVI   0(R10),0
r 2A2=E300D0000090   #          LLGC  R0,0(,R13)
r 2A8=EE2480009000   #          PLO   R2,0(R8),R4,0(R9)
r 2AE=A7F40005       #          J     AFTER
r 2B2=D200A000008F   # PGM      MVC   0(1,R10),X'8F'  interruption code
r 2B8=41500A20       # AFTER    LA    R5,ZEROS
r 2BC=A7490004       #          LGHI  R4,4            protection exception
r 2C0=E370D0010090   #          LLGC  R7,1(,R13)
r 2C6=B92000B7       #          CGR   R11,R7
r 2CA=A7740006       #          JNE   CHECK
r 2CE=41500A00       #          LA    R5,STORED
r 2D2=A7490000       #          LGHI  R4,0            no exception
r 2D6=E360A0000090   # CHECK    LLGC  R6,0(,R10)
r 2DC=B9200064       #          CGR   R6,R4
r 2E0=A7740022       #          JNE   BAD
r 2E4=B9040068       #          LGR   R6,R8
r 2E8=D51F60005000   # OPER     CLC   0(32,R6),0(R5)
r 2EE=A774001B       #          JNE   BAD
r 2F2=A76B1000       #          AGHI  R6,4096
r 2F6=A776FFF9       #          BRCT  R7,OPER
r 2FA=D5FFA1009000   #          CLC   256(256,R10),0(R9)
r 300=A7740012       #          JNE   BAD
r 304=D57FA2009100   #          CLC   512(128,R10),256(R9)
r 30A=A774000D       #          JNE   BAD
r 30E=A7BBFFFF       #          AGHI  R11,-1
r 312=A7B4FF8E       #          JNM   ROUND
r 316=41D0D012       #          LA    R13,18(,R13)
r 31A=A7C6FF87       #          BRCT  R12,CASE
r 31E=D703A010A010   #          XC    X'5010'(4),X'5010' all OK
r 324=B2B20710       # BAD      LPSWE WAIT
r 700=00800001800000000000000000000228 # KEY8     PSW: key 8, 64-bit, CASE
r 710=00020001800000000000000000000000 # WAIT     PSW: end of test
r 800=1A0201400048014801480020007001500150 # CASES    DCSO
r 812=1B0201400048014801480020005001500150 #          CSSTO
r 824=1C0301400048006801480020007000900150 #          CSDSTO
r 836=1D0401400048006800880020009000B000D0 #          CSTSTO
r 848=1E0300000008001001480058006000680150 #          TCS
r 85A=1F0300000008001001480058006000680150 #          TCSG
r 86C=200300000008001001480070008000900150 #          TCSX
r 87E=2103000000080010014800A000C000E00150 #          TCSO
r 890=220400000008001000180060006800700078 #          QCS
r 8A2=230400000008001000180060006800700078 #          QCSG
r 8B4=240400000008001000180080009000A000B0 #          QCSX
r 8C6=2504000000080010001800C000E001000120 #          QCSO
r 8D8=320200000008014801480040004801500150 #          DST
r 8EA=330200000008014801480040004801500150 #          DSTG
r 8FC=340200000008014801480040005001500150 #          DSTX
r 90E=350200000008014801480040006001500150 #          DSTO
r 920=360300000008001001480040004800500150 #          TST
r 932=370300000008001001480040004800500150 #          TSTG
r 944=380300000008001001480040005000600150 #          TSTX
r 956=390300000008001001480040006000800150 #          TSTO
r 968=3A0400000008001000180040004800500058 #          QST
r 97A=3B0400000008001000180040004800500058 #          QSTG
r 98C=3C0400000008001000180040005000600070 #          QSTX
r 99E=3D04000000080010001800400060008000A0 #          QSTO
r 5010=FFFFFFFF # the program did not run
r A00=FF000000000000000000000000000000 # STORED
* r A20=0                                  # ZEROS
ostailor quiet    # the protection exceptions are expected
runtest 2
ostailor default
*Compare
r 5010.4
*Want "Failing function code and operand" 00000000
*Done

*Testcase plo-03-faults, comparison not equal, operand 2 protected
*
* The operand is only fetched, but it is an update-type operand
*
sysclear
archmode z
r 1A0=00000001800000000000000000000200 # z/Arch restart PSW
r 1D0=0002000180000000000000000000DEAD # z/Arch pgm new PSW
r 200=A58F8000       #          LLILL R8,X'8000'      second operand
r 204=A7290090       #          LGHI  R2,X'90'        storage key 9
r 208=B22B0028       #          SSKE  R2,R8
r 20C=A7490001       #          LGHI  R4,1            not equal
r 210=A7090004       #          LGHI  R0,4            compare and swap
r 214=B2B20300       #          LPSWE KEY8
r 218=EE4080000000   # NEXT     PLO   R4,0(R8),0,0
r 21E=B2B20310       #          LPSWE WAIT
r 300=00800001800000000000000000000218 # KEY8     PSW: key 8, 64-bit, NEXT
r 310=00020001800000000000000000000000 # WAIT
*Program 4
runtest 1
gpr
*Gpr 4 0000000000000001
*Done

*Testcase plo-03-faults, access-register mode, R3 = B4 and R3 = B2
*
* Function code 13. Operand 4 is in the secondary space, where pages 8000
* and A000 are real pages C000 and B000; the primary space is real storage.
*
sysclear
archmode z
r 1A0=00000001800000000000000000000200 # z/Arch restart PSW
r 1D0=0002000180000000000000000000DEAD # z/Arch pgm new PSW
r 200=EB110320002F   #          LCTLG C1,C1,ASCES      primary
r 206=EB770328002F   #          LCTLG C7,C7,ASCES+8    secondary
r 20C=A58F8000       #          LLILL R8,X'8000'      second operand
r 210=A59F6000       #          LLILL R9,X'6000'      parameter list
r 214=9A0F0330       #          LAM   A0,A15,ZEROS     ALET 0 = primary
r 218=A709000D       #          LGHI  R0,13            compare and swap and store
r 21C=B2B20300       #          LPSWE ARMODE
r 220=EE0980009000   # NEXT     PLO   0,0(R8),R9,0(R9)  R3 = B4
r 226=9A0F0330       #          LAM   A0,A15,ZEROS
r 22A=41909100       #          LA    R9,256(,R9)      second parameter list
r 22E=41808100       #          LA    R8,256(,R8)
r 232=EE0880009000   #          PLO   0,0(R8),R8,0(R9)  R3 = B2
r 238=B2B20310       #          LPSWE WAIT
r 300=04004001800000000000000000000220 # ARMODE   PSW: DAT, AR mode, 64-bit, NEXT
r 310=00020001800000000000000000000000 # WAIT
r 320=00000000000000200000000000010000 # ASCES    real space, segment table
r 10000=0000000000011000 # segment table entry
r 11040=000000000000C000 # page table entry: 8000 is C000
r 11050=000000000000B000 # page table entry: A000 is B000
r 6018=1111111111111111 # first-operand replacement value
r 6038=3333333333333333 # third operand
r 6044=00000001 # operand-4 ALET: secondary
r 6048=000000000000A000 # operand-4 address
r 6118=2222222222222222 # first-operand replacement value
r 6138=6666666666666666 # third operand
r 6144=00000001 # operand-4 ALET: secondary
r 6148=000000000000A100 # operand-4 address
runtest 1
*Compare
r 8000.8
*Want "R3 = B4, operand 2" 11111111 11111111
r B000.8
*Want "R3 = B4, operand 4" 33333333 33333333
r 8100.8
*Want "R3 = B2, operand 2" 22222222 22222222
r B100.8
*Want "R3 = B2, operand 4" 66666666 66666666
r C100.8
*Want "R3 = B2, secondary space" 00000000 00000000
*Done
