* BRANCH IN SUBSPACE GROUP (BSG) in the three addressing modes
*
* For each case: the PSW (EPSW) at the branch target, and R1. In the 24-bit
* and 31-bit modes bit 32 of R2 sets the new mode, and bits 0-31 of R1 are
* not changed. In the 64-bit mode the whole R2 is the branch address and the
* mode does not change. 4000 and 5000 are where a 24-bit address would go.
*
* The address spaces are real spaces. The last BSG goes to an address above
* 4 GB, that does not exist: addressing exception.
*

*Testcase BSG in the 24-bit, 31-bit and 64-bit addressing modes
sysclear
archlvl z/Arch
mainsize 32M
r 1A0=00000001800000000000000000002000
r 1D0=0000000180000000000000000000227C
r 2000=A57F8000      # llill %r7, 32768
r 2004=A5DF7000      # llill %r13, 28672
r 2008=EB1FD108002F  # lctlg %c1, %c15, 264(%r13)
r 200E=C01000000008  # larl %r1, 201E
r 2014=E310D0380024  # stg %r1, 56(%r13)
r 201A=B2B2D030      # lpswe 48(%r13)
r 201E=A799FFFF      # lghi %r9, -1
r 2022=C0A00000000F  # larl %r10, 2040
r 2028=C0A812345678  # iihf %r10, 305419896
r 202E=A7890000      # lghi %r8, 0
r 2032=B24E00A8      # sar %a10, %r8
r 2036=010C          # sam24
r 2038=B258009A      # bsg %r9, %r10
r 203C=A7F4011E      # j 2278
r 2040=B98D0001      # epsw %r0, %r1
r 2044=010E          # sam64
r 2046=90017000      # stm %r0, %r1, 0(%r7)
r 204A=E39070080024  # stg %r9, 8(%r7)
r 2050=0707          # nopr %r7
r 2052=A799FFFF      # lghi %r9, -1
r 2056=C0A000000011  # larl %r10, 2078
r 205C=A5A28000      # iilh %r10, 32768
r 2060=C0A812345678  # iihf %r10, 305419896
r 2066=A7890000      # lghi %r8, 0
r 206A=B24E00A8      # sar %a10, %r8
r 206E=010C          # sam24
r 2070=B258009A      # bsg %r9, %r10
r 2074=A7F40102      # j 2278
r 2078=B98D0001      # epsw %r0, %r1
r 207C=010E          # sam64
r 207E=90017010      # stm %r0, %r1, 16(%r7)
r 2082=E39070180024  # stg %r9, 24(%r7)
r 2088=0707          # nopr %r7
r 208A=A799FFFF      # lghi %r9, -1
r 208E=C0A00000000F  # larl %r10, 20AC
r 2094=C0A812345678  # iihf %r10, 305419896
r 209A=A7890000      # lghi %r8, 0
r 209E=B24E00A8      # sar %a10, %r8
r 20A2=010D          # sam31
r 20A4=B258009A      # bsg %r9, %r10
r 20A8=A7F400E8      # j 2278
r 20AC=B98D0001      # epsw %r0, %r1
r 20B0=010E          # sam64
r 20B2=90017020      # stm %r0, %r1, 32(%r7)
r 20B6=E39070280024  # stg %r9, 40(%r7)
r 20BC=0707          # nopr %r7
r 20BE=A799FFFF      # lghi %r9, -1
r 20C2=C0A000000011  # larl %r10, 20E4
r 20C8=A5A28000      # iilh %r10, 32768
r 20CC=C0A812345678  # iihf %r10, 305419896
r 20D2=A7890000      # lghi %r8, 0
r 20D6=B24E00A8      # sar %a10, %r8
r 20DA=010D          # sam31
r 20DC=B258009A      # bsg %r9, %r10
r 20E0=A7F400CC      # j 2278
r 20E4=B98D0001      # epsw %r0, %r1
r 20E8=010E          # sam64
r 20EA=90017030      # stm %r0, %r1, 48(%r7)
r 20EE=E39070380024  # stg %r9, 56(%r7)
r 20F4=0707          # nopr %r7
r 20F6=A799FFFF      # lghi %r9, -1
r 20FA=C0A00000000C  # larl %r10, 2112
r 2100=A7890000      # lghi %r8, 0
r 2104=B24E00A8      # sar %a10, %r8
r 2108=010E          # sam64
r 210A=B258009A      # bsg %r9, %r10
r 210E=A7F400B5      # j 2278
r 2112=B98D0001      # epsw %r0, %r1
r 2116=010E          # sam64
r 2118=90017040      # stm %r0, %r1, 64(%r7)
r 211C=E39070480024  # stg %r9, 72(%r7)
r 2122=0707          # nopr %r7
r 2124=A799FFFF      # lghi %r9, -1
r 2128=C0A00000000F  # larl %r10, 2146
r 212E=C0A812345678  # iihf %r10, 305419896
r 2134=A7890001      # lghi %r8, 1
r 2138=B24E00A8      # sar %a10, %r8
r 213C=010C          # sam24
r 213E=B258009A      # bsg %r9, %r10
r 2142=A7F4009B      # j 2278
r 2146=B98D0001      # epsw %r0, %r1
r 214A=010E          # sam64
r 214C=90017050      # stm %r0, %r1, 80(%r7)
r 2150=E39070580024  # stg %r9, 88(%r7)
r 2156=0707          # nopr %r7
r 2158=A799FFFF      # lghi %r9, -1
r 215C=C0A000000011  # larl %r10, 217E
r 2162=A5A28000      # iilh %r10, 32768
r 2166=C0A812345678  # iihf %r10, 305419896
r 216C=A7890001      # lghi %r8, 1
r 2170=B24E00A8      # sar %a10, %r8
r 2174=010C          # sam24
r 2176=B258009A      # bsg %r9, %r10
r 217A=A7F4007F      # j 2278
r 217E=B98D0001      # epsw %r0, %r1
r 2182=010E          # sam64
r 2184=90017060      # stm %r0, %r1, 96(%r7)
r 2188=E39070680024  # stg %r9, 104(%r7)
r 218E=0707          # nopr %r7
r 2190=A799FFFF      # lghi %r9, -1
r 2194=C0A00000000F  # larl %r10, 21B2
r 219A=C0A812345678  # iihf %r10, 305419896
r 21A0=A7890001      # lghi %r8, 1
r 21A4=B24E00A8      # sar %a10, %r8
r 21A8=010D          # sam31
r 21AA=B258009A      # bsg %r9, %r10
r 21AE=A7F40065      # j 2278
r 21B2=B98D0001      # epsw %r0, %r1
r 21B6=010E          # sam64
r 21B8=90017070      # stm %r0, %r1, 112(%r7)
r 21BC=E39070780024  # stg %r9, 120(%r7)
r 21C2=0707          # nopr %r7
r 21C4=A799FFFF      # lghi %r9, -1
r 21C8=C0A000000011  # larl %r10, 21EA
r 21CE=A5A28000      # iilh %r10, 32768
r 21D2=C0A812345678  # iihf %r10, 305419896
r 21D8=A7890001      # lghi %r8, 1
r 21DC=B24E00A8      # sar %a10, %r8
r 21E0=010D          # sam31
r 21E2=B258009A      # bsg %r9, %r10
r 21E6=A7F40049      # j 2278
r 21EA=B98D0001      # epsw %r0, %r1
r 21EE=010E          # sam64
r 21F0=90017080      # stm %r0, %r1, 128(%r7)
r 21F4=E39070880024  # stg %r9, 136(%r7)
r 21FA=0707          # nopr %r7
r 21FC=A799FFFF      # lghi %r9, -1
r 2200=C0A00000000C  # larl %r10, 2218
r 2206=A7890001      # lghi %r8, 1
r 220A=B24E00A8      # sar %a10, %r8
r 220E=010E          # sam64
r 2210=B258009A      # bsg %r9, %r10
r 2214=A7F40032      # j 2278
r 2218=B98D0001      # epsw %r0, %r1
r 221C=010E          # sam64
r 221E=90017090      # stm %r0, %r1, 144(%r7)
r 2222=E39070980024  # stg %r9, 152(%r7)
r 2228=0707          # nopr %r7
r 222A=A799FFFF      # lghi %r9, -1
r 222E=E3A0D2A00004  # lg %r10, 672(%r13)
r 2234=A7890000      # lghi %r8, 0
r 2238=B24E00A8      # sar %a10, %r8
r 223C=010E          # sam64
r 223E=B258009A      # bsg %r9, %r10
r 2242=A7F4001B      # j 2278
r 2246=0707          # nopr %r7
r 2248=A799FFFF      # lghi %r9, -1
r 224C=E3A0D2B00004  # lg %r10, 688(%r13)
r 2252=A7890001      # lghi %r8, 1
r 2256=B24E00A8      # sar %a10, %r8
r 225A=010E          # sam64
r 225C=B258009A      # bsg %r9, %r10
r 2260=A7F4000C      # j 2278
r 2264=0707          # nopr %r7
r 2266=A7890000      # lghi %r8, 0
r 226A=B24E00A8      # sar %a10, %r8
r 226E=E3A0D0800004  # lg %r10, 128(%r13)
r 2274=B258009A      # bsg %r9, %r10
r 2278=B2B2D070      # lpswe 112(%r13)
r 227C=D20F70C00150  # mvc 192(16,%r7), 336
r 2282=D20170D0008E  # mvc 208(2,%r7), 142
r 2288=B2B2D060      # lpswe 96(%r13)
r 1004000=B98D0001      # epsw %r0, %r1
r 1004004=010E          # sam64
r 1004006=900170A0      # stm %r0, %r1, 160(%r7)
r 100400A=E39070A80024  # stg %r9, 168(%r7)
r 1004010=E3B0D2A80004  # lg %r11, 680(%r13)
r 1004016=07FB          # br %r11
r 1004018=B98D0001      # epsw %r0, %r1
r 100401C=010E          # sam64
r 100401E=900170B0      # stm %r0, %r1, 176(%r7)
r 1004022=E39070B80024  # stg %r9, 184(%r7)
r 1004028=E3B0D2B80004  # lg %r11, 696(%r13)
r 100402E=07FB          # br %r11
r 4000=B2B2D070      # lpswe 112(%r13)
r 5000=B2B2D070      # lpswe 112(%r13)
r 7030=0400000180000000
r 7060=00020001800000000000000000000000
r 7070=00020001800000000000000000000BAD
r 7108=0000000000000020
r 7110=0000000000010000
r 7128=0000000000011440
r 7138=0000000000000020
r 7160=0000000000000000
r 7168=0000000000000020
r 7080=0000000100005000
r 72A0=00000000010040000000000000002246
r 72B0=00000000010040180000000000002264
r 10000=0001144000011500
r 11440=0001160000000000000000000000002000000000000000008001020000000000
r 11500=0001160000000000000000000000022000000000000000008001020000000000
*Program 5
runtest 2
*Compare
r 8000.10
*Want "24 to 24, base space" 04000000 00000000 FFFFFFFF 0000203C
r 8010.10
*Want "24 to 31, base space" 04000000 80000000 FFFFFFFF 00002074
r 8020.10
*Want "31 to 24, base space" 04000000 00000000 FFFFFFFF 800020A8
r 8030.10
*Want "31 to 31, base space" 04000000 80000000 FFFFFFFF 800020E0
r 8040.10
*Want "64, base space" 04000001 80000000 00000000 0000210E
r 8050.10
*Want "24 to 24, subspace" 04000000 00000000 FFFFFFFF 00002142
r 8060.10
*Want "24 to 31, subspace" 04000000 80000000 FFFFFFFF 0000217A
r 8070.10
*Want "31 to 24, subspace" 04000000 00000000 FFFFFFFF 800021AE
r 8080.10
*Want "31 to 31, subspace" 04000000 80000000 FFFFFFFF 800021E6
r 8090.10
*Want "64, subspace" 04000001 80000000 00000000 00002214
r 80A0.10
*Want "64, above 16 MB, base space" 04000001 80000000 00000000 00002242
r 80B0.10
*Want "64, above 16 MB, subspace" 04000001 80000000 00000000 00002260
r 80C0.C
*Want "64, above 4 GB: old PSW, bits 0-95" 04000001 80000000 00000001
r 80D0.2
*Want "64, above 4 GB: code" 0005
*Done

sysclear
mainsize 1
