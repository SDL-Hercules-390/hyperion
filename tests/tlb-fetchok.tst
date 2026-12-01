* TLB fast path for pure reads (fetchok): a read of a page that is not fetch-protected hits the
* TLB for any access key; a page that is fetch-protected must keep protecting. Dynamic address
* translation is ON (the TLB is not used in real mode). Expected values follow the Principles
* of Operation, not Hercules.

*Testcase tlb-fetchok key-8 reads of a key-0 page, then fetch protection
mainsize    1
numcpu      1
archlvl     ESA/390
sysclear

r 0=0008000080000200                        # Restart new PSW (EC mode, 31-bit)
r 68=000A00008000DEAD                       # Program new PSW: disabled wait

* DAT: segment table 10000 (64 segments), segment 0 -> page table 11000 (16 entries, identity).
r 10000=00011000
r 11000=0000000000001000000020000000300000004000000050000000600000007000
r 11020=00008000000090000000A0000000B0000000C0000000D0000000E0000000F000
r 1E8=00B000E0                              # CR0: ESA/390 translation format (1M segments, 4K pages)
r 1EC=00010000                              # CR1 = segment table designation
r 1F8=0488000080000300                      # PSW: DAT on, key 8, EC, 31-bit, IA 300
r 4000=12345678

r 200=B70101E8              # LCTL 0,1,1E8
r 204=820001F8              # LPSW  1F8        (DAT on from here)
r 300=A7584000              # LHI   5,x'4000'
r 304=A7680000              # LHI   6,0           key 0, F=0
r 308=B22B0065              # SSKE  6,5
r 30C=A7F80064              # LHI   15,100
r 310=58305000              # L     3,0(0,5)      key 8 reads a key-0 page: allowed, cached (hits for any key)
r 314=A7F6FFFE              # BRCT  15,x'310'
r 318=A7780008              # LHI   7,x'08'       key 0, F=1
r 31C=B22B0075              # SSKE  7,5
r 320=58405000              # L     4,0(0,5)      protection exception
r 324=82000328              # LPSW  (not reached)

*Program 4
runtest .5

*Compare
gpr
*Gpr 3 12345678
*Gpr 4 00000000
*Gpr 15 00000000
*Done

*Testcase tlb-fetchok fetch-protected key-8 page read with key 8 (cached), then key 9
mainsize    1
numcpu      1
archlvl     ESA/390
sysclear

r 0=0008000080000200                        # Restart new PSW (EC mode, 31-bit)
r 68=000A00008000DEAD                       # Program new PSW: disabled wait

* DAT: segment table 10000 (64 segments), segment 0 -> page table 11000 (16 entries, identity).
r 10000=00011000
r 11000=0000000000001000000020000000300000004000000050000000600000007000
r 11020=00008000000090000000A0000000B0000000C0000000D0000000E0000000F000
r 1E8=00B000E0                              # CR0: ESA/390 translation format (1M segments, 4K pages)
r 1EC=00010000                              # CR1 = segment table designation
r 1F8=0488000080000300                      # PSW: DAT on, key 8, EC, 31-bit, IA 300
r 4000=12345678

r 200=B70101E8              # LCTL 0,1,1E8
r 204=820001F8              # LPSW  1F8        (DAT on from here)
r 300=A7584000              # LHI   5,x'4000'
r 304=A7680088              # LHI   6,x'88'       key 8, F=1
r 308=B22B0065              # SSKE  6,5
r 30C=A7F80064              # LHI   15,100
r 310=58305000              # L     3,0(0,5)      key match: allowed, cached (fetchok must be 0)
r 314=A7F6FFFE              # BRCT  15,x'310'
r 318=B20A0090              # SPKA  x'90'         PSW key 9
r 31C=58405000              # L     4,0(0,5)      key 9 on a fetch-protected key-8 page: protection exception
r 320=82000328              # LPSW  (not reached)

*Program 4
runtest .5

*Compare
gpr
*Gpr 3 12345678
*Gpr 4 00000000
*Gpr 15 00000000
*Done
