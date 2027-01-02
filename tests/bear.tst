* Breaking-event-address register (BEAR) and BEAR-enhancement facility (193)
*
* Each case loads 12345678_12345678 in the BEAR with LBEAR, executes one
* instruction and stores the BEAR with STBEAR. After a breaking event the
* BEAR is the address of the instruction, or of the EX or EXRL that
* executed it; otherwise it keeps the value that was loaded.
*
* Branches and the control instructions are at 2000 and, to change to a
* smaller addressing mode, at 1000100. The results are at 8000, and those
* of the program interruptions at A000: BEAR, location 110 and code.
*

*Testcase BEAR after branches, LBEAR, STBEAR and LPSWEY
sysclear
archlvl z/Arch
mainsize 32M
facility enable 193
r 1A0=00000001800000000000000000002000
r 1C0=00000001800000000000000000002978
r 1D0=00000001800000000000000000002966
r 2000=A5DE0000      # llilh %r13, 0
r 2004=A5D37000      # iill %r13, 28672
r 2008=A57F8000      # llill %r7, 32768
r 200C=C0A000000009  # larl %r10, 201E
r 2012=B200D000      # lbear 0(%r13)
r 2016=45E0A000      # bal %r14, 0(%r10)
r 201A=A7F4049E      # j 2956
r 201E=B2017000      # stbear 0(%r7)
r 2022=C0A000000008  # larl %r10, 2032
r 2028=B200D000      # lbear 0(%r13)
r 202C=05EA          # balr %r14, %r10
r 202E=A7F40494      # j 2956
r 2032=B2017008      # stbear 8(%r7)
r 2036=C0A000000009  # larl %r10, 2048
r 203C=B200D000      # lbear 0(%r13)
r 2040=4DE0A000      # bas %r14, 0(%r10)
r 2044=A7F40489      # j 2956
r 2048=B2017010      # stbear 16(%r7)
r 204C=C0A000000008  # larl %r10, 205C
r 2052=B200D000      # lbear 0(%r13)
r 2056=0DEA          # basr %r14, %r10
r 2058=A7F4047F      # j 2956
r 205C=B2017018      # stbear 24(%r7)
r 2060=C0A000000009  # larl %r10, 2072
r 2066=B200D000      # lbear 0(%r13)
r 206A=47F0A000      # b 0(%r10)
r 206E=A7F40474      # j 2956
r 2072=B2017020      # stbear 32(%r7)
r 2076=C0A000000008  # larl %r10, 2086
r 207C=B200D000      # lbear 0(%r13)
r 2080=07FA          # br %r10
r 2082=A7F4046A      # j 2956
r 2086=B2017028      # stbear 40(%r7)
r 208A=C0A00000000D  # larl %r10, 20A4
r 2090=E3A007F00024  # stg %r10, 2032
r 2096=B200D000      # lbear 0(%r13)
r 209A=E3F007F00047  # bi 2032
r 20A0=A7F4045B      # j 2956
r 20A4=B2017030      # stbear 48(%r7)
r 20A8=C0A000000012  # larl %r10, 20CC
r 20AE=A7190002      # lghi %r1, 2
r 20B2=A7490001      # lghi %r4, 1
r 20B6=A7590000      # lghi %r5, 0
r 20BA=C01800000002  # iihf %r1, 2
r 20C0=B200D000      # lbear 0(%r13)
r 20C4=4610A000      # bct %r1, 0(%r10)
r 20C8=A7F40447      # j 2956
r 20CC=B2017038      # stbear 56(%r7)
r 20D0=C0A000000011  # larl %r10, 20F2
r 20D6=A7190002      # lghi %r1, 2
r 20DA=A7490001      # lghi %r4, 1
r 20DE=A7590000      # lghi %r5, 0
r 20E2=C01800000002  # iihf %r1, 2
r 20E8=B200D000      # lbear 0(%r13)
r 20EC=061A          # bctr %r1, %r10
r 20EE=A7F40434      # j 2956
r 20F2=B2017040      # stbear 64(%r7)
r 20F6=C0A000000013  # larl %r10, 211C
r 20FC=A7190002      # lghi %r1, 2
r 2100=A7490001      # lghi %r4, 1
r 2104=A7590000      # lghi %r5, 0
r 2108=C01800000002  # iihf %r1, 2
r 210E=B200D000      # lbear 0(%r13)
r 2112=E310A0000046  # bctg %r1, 0(%r10)
r 2118=A7F4041F      # j 2956
r 211C=B2017048      # stbear 72(%r7)
r 2120=C0A000000012  # larl %r10, 2144
r 2126=A7190002      # lghi %r1, 2
r 212A=A7490001      # lghi %r4, 1
r 212E=A7590000      # lghi %r5, 0
r 2132=C01800000002  # iihf %r1, 2
r 2138=B200D000      # lbear 0(%r13)
r 213C=B946001A      # bctgr %r1, %r10
r 2140=A7F4040B      # j 2956
r 2144=B2017050      # stbear 80(%r7)
r 2148=C0A00000000F  # larl %r10, 2166
r 214E=A7190005      # lghi %r1, 5
r 2152=A7490001      # lghi %r4, 1
r 2156=A7590001      # lghi %r5, 1
r 215A=B200D000      # lbear 0(%r13)
r 215E=8614A000      # bxh %r1, %r4, 0(%r10)
r 2162=A7F403FA      # j 2956
r 2166=B2017058      # stbear 88(%r7)
r 216A=C0A000000010  # larl %r10, 218A
r 2170=A7190005      # lghi %r1, 5
r 2174=A7490001      # lghi %r4, 1
r 2178=A7590001      # lghi %r5, 1
r 217C=B200D000      # lbear 0(%r13)
r 2180=EB14A0000044  # bxhg %r1, %r4, 0(%r10)
r 2186=A7F403E8      # j 2956
r 218A=B2017060      # stbear 96(%r7)
r 218E=C0A00000000F  # larl %r10, 21AC
r 2194=A7190001      # lghi %r1, 1
r 2198=A7490001      # lghi %r4, 1
r 219C=A7590009      # lghi %r5, 9
r 21A0=B200D000      # lbear 0(%r13)
r 21A4=8714A000      # bxle %r1, %r4, 0(%r10)
r 21A8=A7F403D7      # j 2956
r 21AC=B2017068      # stbear 104(%r7)
r 21B0=C0A000000010  # larl %r10, 21D0
r 21B6=A7190001      # lghi %r1, 1
r 21BA=A7490001      # lghi %r4, 1
r 21BE=A7590009      # lghi %r5, 9
r 21C2=B200D000      # lbear 0(%r13)
r 21C6=EB14A0000045  # bxleg %r1, %r4, 0(%r10)
r 21CC=A7F403C5      # j 2956
r 21D0=B2017070      # stbear 112(%r7)
r 21D4=C0A000000009  # larl %r10, 21E6
r 21DA=B200D000      # lbear 0(%r13)
r 21DE=A7F40004      # j 21E6
r 21E2=A7F403BA      # j 2956
r 21E6=B2017078      # stbear 120(%r7)
r 21EA=C0A00000000A  # larl %r10, 21FE
r 21F0=B200D000      # lbear 0(%r13)
r 21F4=C0F400000005  # jg 21FE
r 21FA=A7F403AE      # j 2956
r 21FE=B2017080      # stbear 128(%r7)
r 2202=C0A000000012  # larl %r10, 2226
r 2208=A7190002      # lghi %r1, 2
r 220C=A7490001      # lghi %r4, 1
r 2210=A7590000      # lghi %r5, 0
r 2214=C01800000002  # iihf %r1, 2
r 221A=B200D000      # lbear 0(%r13)
r 221E=A7160004      # brct %r1, 2226
r 2222=A7F4039A      # j 2956
r 2226=B2017088      # stbear 136(%r7)
r 222A=C0A000000012  # larl %r10, 224E
r 2230=A7190002      # lghi %r1, 2
r 2234=A7490001      # lghi %r4, 1
r 2238=A7590000      # lghi %r5, 0
r 223C=C01800000002  # iihf %r1, 2
r 2242=B200D000      # lbear 0(%r13)
r 2246=A7170004      # brctg %r1, 224E
r 224A=A7F40386      # j 2956
r 224E=B2017090      # stbear 144(%r7)
r 2252=C0A000000013  # larl %r10, 2278
r 2258=A7190002      # lghi %r1, 2
r 225C=A7490001      # lghi %r4, 1
r 2260=A7590000      # lghi %r5, 0
r 2264=C01800000002  # iihf %r1, 2
r 226A=B200D000      # lbear 0(%r13)
r 226E=CC1600000005  # brcth %r1, 2278
r 2274=A7F40371      # j 2956
r 2278=B2017098      # stbear 152(%r7)
r 227C=C0A00000000F  # larl %r10, 229A
r 2282=A7190005      # lghi %r1, 5
r 2286=A7490001      # lghi %r4, 1
r 228A=A7590001      # lghi %r5, 1
r 228E=B200D000      # lbear 0(%r13)
r 2292=84140004      # brxh %r1, %r4, 229A
r 2296=A7F40360      # j 2956
r 229A=B20170A0      # stbear 160(%r7)
r 229E=C0A000000010  # larl %r10, 22BE
r 22A4=A7190005      # lghi %r1, 5
r 22A8=A7490001      # lghi %r4, 1
r 22AC=A7590001      # lghi %r5, 1
r 22B0=B200D000      # lbear 0(%r13)
r 22B4=EC1400050044  # brxhg %r1, %r4, 22BE
r 22BA=A7F4034E      # j 2956
r 22BE=B20170A8      # stbear 168(%r7)
r 22C2=C0A00000000F  # larl %r10, 22E0
r 22C8=A7190001      # lghi %r1, 1
r 22CC=A7490001      # lghi %r4, 1
r 22D0=A7590009      # lghi %r5, 9
r 22D4=B200D000      # lbear 0(%r13)
r 22D8=85140004      # brxle %r1, %r4, 22E0
r 22DC=A7F4033D      # j 2956
r 22E0=B20170B0      # stbear 176(%r7)
r 22E4=C0A000000010  # larl %r10, 2304
r 22EA=A7190001      # lghi %r1, 1
r 22EE=A7490001      # lghi %r4, 1
r 22F2=A7590009      # lghi %r5, 9
r 22F6=B200D000      # lbear 0(%r13)
r 22FA=EC1400050045  # brxlg %r1, %r4, 2304
r 2300=A7F4032B      # j 2956
r 2304=B20170B8      # stbear 184(%r7)
r 2308=C0A000000010  # larl %r10, 2328
r 230E=A7190001      # lghi %r1, 1
r 2312=A7290001      # lghi %r2, 1
r 2316=A7390002      # lghi %r3, 2
r 231A=B200D000      # lbear 0(%r13)
r 231E=EC12A00080F6  # crbe %r1, %r2, 0(%r10)
r 2324=A7F40319      # j 2956
r 2328=B20170C0      # stbear 192(%r7)
r 232C=C0A000000010  # larl %r10, 234C
r 2332=A7190001      # lghi %r1, 1
r 2336=A7290001      # lghi %r2, 1
r 233A=A7390002      # lghi %r3, 2
r 233E=B200D000      # lbear 0(%r13)
r 2342=EC12A00080E4  # cgrbe %r1, %r2, 0(%r10)
r 2348=A7F40307      # j 2956
r 234C=B20170C8      # stbear 200(%r7)
r 2350=C0A000000010  # larl %r10, 2370
r 2356=A7190001      # lghi %r1, 1
r 235A=A7290001      # lghi %r2, 1
r 235E=A7390002      # lghi %r3, 2
r 2362=B200D000      # lbear 0(%r13)
r 2366=EC1200058076  # crje %r1, %r2, 2370
r 236C=A7F402F5      # j 2956
r 2370=B20170D0      # stbear 208(%r7)
r 2374=C0A000000010  # larl %r10, 2394
r 237A=A7190001      # lghi %r1, 1
r 237E=A7290001      # lghi %r2, 1
r 2382=A7390002      # lghi %r3, 2
r 2386=B200D000      # lbear 0(%r13)
r 238A=EC1200058064  # cgrje %r1, %r2, 2394
r 2390=A7F402E3      # j 2956
r 2394=B20170D8      # stbear 216(%r7)
r 2398=C0A000000010  # larl %r10, 23B8
r 239E=A7190001      # lghi %r1, 1
r 23A2=A7290001      # lghi %r2, 1
r 23A6=A7390002      # lghi %r3, 2
r 23AA=B200D000      # lbear 0(%r13)
r 23AE=EC18A00001FE  # cibe %r1, 1, 0(%r10)
r 23B4=A7F402D1      # j 2956
r 23B8=B20170E0      # stbear 224(%r7)
r 23BC=C0A000000010  # larl %r10, 23DC
r 23C2=A7190001      # lghi %r1, 1
r 23C6=A7290001      # lghi %r2, 1
r 23CA=A7390002      # lghi %r3, 2
r 23CE=B200D000      # lbear 0(%r13)
r 23D2=EC18A00001FC  # cgibe %r1, 1, 0(%r10)
r 23D8=A7F402BF      # j 2956
r 23DC=B20170E8      # stbear 232(%r7)
r 23E0=C0A000000010  # larl %r10, 2400
r 23E6=A7190001      # lghi %r1, 1
r 23EA=A7290001      # lghi %r2, 1
r 23EE=A7390002      # lghi %r3, 2
r 23F2=B200D000      # lbear 0(%r13)
r 23F6=EC180005017E  # cije %r1, 1, 2400
r 23FC=A7F402AD      # j 2956
r 2400=B20170F0      # stbear 240(%r7)
r 2404=C0A000000010  # larl %r10, 2424
r 240A=A7190001      # lghi %r1, 1
r 240E=A7290001      # lghi %r2, 1
r 2412=A7390002      # lghi %r3, 2
r 2416=B200D000      # lbear 0(%r13)
r 241A=EC180005017C  # cgije %r1, 1, 2424
r 2420=A7F4029B      # j 2956
r 2424=B20170F8      # stbear 248(%r7)
r 2428=C0A000000010  # larl %r10, 2448
r 242E=A7190001      # lghi %r1, 1
r 2432=A7290001      # lghi %r2, 1
r 2436=A7390002      # lghi %r3, 2
r 243A=B200D000      # lbear 0(%r13)
r 243E=EC12A00080F7  # clrbe %r1, %r2, 0(%r10)
r 2444=A7F40289      # j 2956
r 2448=B2017100      # stbear 256(%r7)
r 244C=C0A000000010  # larl %r10, 246C
r 2452=A7190001      # lghi %r1, 1
r 2456=A7290001      # lghi %r2, 1
r 245A=A7390002      # lghi %r3, 2
r 245E=B200D000      # lbear 0(%r13)
r 2462=EC12A00080E5  # clgrbe %r1, %r2, 0(%r10)
r 2468=A7F40277      # j 2956
r 246C=B2017108      # stbear 264(%r7)
r 2470=C0A000000010  # larl %r10, 2490
r 2476=A7190001      # lghi %r1, 1
r 247A=A7290001      # lghi %r2, 1
r 247E=A7390002      # lghi %r3, 2
r 2482=B200D000      # lbear 0(%r13)
r 2486=EC1200058077  # clrje %r1, %r2, 2490
r 248C=A7F40265      # j 2956
r 2490=B2017110      # stbear 272(%r7)
r 2494=C0A000000010  # larl %r10, 24B4
r 249A=A7190001      # lghi %r1, 1
r 249E=A7290001      # lghi %r2, 1
r 24A2=A7390002      # lghi %r3, 2
r 24A6=B200D000      # lbear 0(%r13)
r 24AA=EC1200058065  # clgrje %r1, %r2, 24B4
r 24B0=A7F40253      # j 2956
r 24B4=B2017118      # stbear 280(%r7)
r 24B8=C0A000000010  # larl %r10, 24D8
r 24BE=A7190001      # lghi %r1, 1
r 24C2=A7290001      # lghi %r2, 1
r 24C6=A7390002      # lghi %r3, 2
r 24CA=B200D000      # lbear 0(%r13)
r 24CE=EC18A00001FF  # clibe %r1, 1, 0(%r10)
r 24D4=A7F40241      # j 2956
r 24D8=B2017120      # stbear 288(%r7)
r 24DC=C0A000000010  # larl %r10, 24FC
r 24E2=A7190001      # lghi %r1, 1
r 24E6=A7290001      # lghi %r2, 1
r 24EA=A7390002      # lghi %r3, 2
r 24EE=B200D000      # lbear 0(%r13)
r 24F2=EC18A00001FD  # clgibe %r1, 1, 0(%r10)
r 24F8=A7F4022F      # j 2956
r 24FC=B2017128      # stbear 296(%r7)
r 2500=C0A000000010  # larl %r10, 2520
r 2506=A7190001      # lghi %r1, 1
r 250A=A7290001      # lghi %r2, 1
r 250E=A7390002      # lghi %r3, 2
r 2512=B200D000      # lbear 0(%r13)
r 2516=EC180005017F  # clije %r1, 1, 2520
r 251C=A7F4021D      # j 2956
r 2520=B2017130      # stbear 304(%r7)
r 2524=C0A000000010  # larl %r10, 2544
r 252A=A7190001      # lghi %r1, 1
r 252E=A7290001      # lghi %r2, 1
r 2532=A7390002      # lghi %r3, 2
r 2536=B200D000      # lbear 0(%r13)
r 253A=EC180005017D  # clgije %r1, 1, 2544
r 2540=A7F4020B      # j 2956
r 2544=B2017138      # stbear 312(%r7)
r 2548=C0A000000009  # larl %r10, 255A
r 254E=B200D000      # lbear 0(%r13)
r 2552=A7E50004      # bras %r14, 255A
r 2556=A7F40200      # j 2956
r 255A=B2017140      # stbear 320(%r7)
r 255E=C0A00000000A  # larl %r10, 2572
r 2564=B200D000      # lbear 0(%r13)
r 2568=C0E500000005  # brasl %r14, 2572
r 256E=A7F401F4      # j 2956
r 2572=B2017148      # stbear 328(%r7)
r 2576=C0A00000000A  # larl %r10, 258A
r 257C=A5AB0001      # oill %r10, 1
r 2580=B200D000      # lbear 0(%r13)
r 2584=0CEA          # bassm %r14, %r10
r 2586=A7F401E8      # j 2956
r 258A=B2017150      # stbear 336(%r7)
r 258E=C0A00000000A  # larl %r10, 25A2
r 2594=A5AB0001      # oill %r10, 1
r 2598=B200D000      # lbear 0(%r13)
r 259C=0B0A          # bsm %r0, %r10
r 259E=A7F401DC      # j 2956
r 25A2=B2017158      # stbear 344(%r7)
r 25A6=C0A000000013  # larl %r10, 25CC
r 25AC=A5AA8000      # oilh %r10, 32768
r 25B0=50A007E4      # st %r10, 2020
r 25B4=E54407E00008  # mvhhi 2016, 8
r 25BA=E54407E20000  # mvhhi 2018, 0
r 25C0=B200D000      # lbear 0(%r13)
r 25C4=820007E0      # lpsw 2016
r 25C8=A7F401C7      # j 2956
r 25CC=B2017160      # stbear 352(%r7)
r 25D0=010E          # sam64
r 25D2=C0A00000000C  # larl %r10, 25EA
r 25D8=E3A0D0180024  # stg %r10, 24(%r13)
r 25DE=B200D000      # lbear 0(%r13)
r 25E2=B2B2D010      # lpswe 16(%r13)
r 25E6=A7F401B8      # j 2956
r 25EA=B2017168      # stbear 360(%r7)
r 25EE=C0A00000000C  # larl %r10, 2606
r 25F4=C060000001B3  # larl %r6, 295A
r 25FA=B200D000      # lbear 0(%r13)
r 25FE=44006000      # ex 0, 0(%r6)
r 2602=A7F401AA      # j 2956
r 2606=B2017170      # stbear 368(%r7)
r 260A=C0A00000000A  # larl %r10, 261E
r 2610=B200D000      # lbear 0(%r13)
r 2614=C600000001A3  # exrl 0, 295A
r 261A=A7F4019E      # j 2956
r 261E=B2017178      # stbear 376(%r7)
r 2622=C0A00000000D  # larl %r10, 263C
r 2628=E3A0D0180024  # stg %r10, 24(%r13)
r 262E=B200D000      # lbear 0(%r13)
r 2632=C60000000195  # exrl 0, 295C
r 2638=A7F4018F      # j 2956
r 263C=B2017180      # stbear 384(%r7)
r 2640=C0A000000007  # larl %r10, 264E
r 2646=B200D000      # lbear 0(%r13)
r 264A=A7040186      # jnop 2956
r 264E=B2017188      # stbear 392(%r7)
r 2652=C0A000000009  # larl %r10, 2664
r 2658=A7190001      # lghi %r1, 1
r 265C=B200D000      # lbear 0(%r13)
r 2660=4610A000      # bct %r1, 0(%r10)
r 2664=B2017190      # stbear 400(%r7)
r 2668=C0A000000006  # larl %r10, 2674
r 266E=B200D000      # lbear 0(%r13)
r 2672=0707          # nopr %r7
r 2674=B2017198      # stbear 408(%r7)
r 2678=C0A00000000D  # larl %r10, 2692
r 267E=E3A0D0180024  # stg %r10, 24(%r13)
r 2684=B200D000      # lbear 0(%r13)
r 2688=EB00D0100071  # lpswey 16(%r13)
r 268E=A7F40164      # j 2956
r 2692=B20171A0      # stbear 416(%r7)
r 2696=C0A000000011  # larl %r10, 26B8
r 269C=E3A0D0180024  # stg %r10, 24(%r13)
r 26A2=A7697FFF      # lghi %r6, 32767
r 26A6=A76B0001      # aghi %r6, 1
r 26AA=B200D000      # lbear 0(%r13)
r 26AE=EB006010FF71  # lpswey -4080(%r6)
r 26B4=A7F40151      # j 2956
r 26B8=B20171A8      # stbear 424(%r7)
r 26BC=C0A00000000D  # larl %r10, 26D6
r 26C2=E3A0D0180024  # stg %r10, 24(%r13)
r 26C8=B200D000      # lbear 0(%r13)
r 26CC=C6000000014A  # exrl 0, 2960
r 26D2=A7F40142      # j 2956
r 26D6=B20171B0      # stbear 432(%r7)
r 26DA=C0A000000006  # larl %r10, 26E6
r 26E0=B200D000      # lbear 0(%r13)
r 26E4=0A07          # svc 7
r 26E6=B20171B8      # stbear 440(%r7)
r 26EA=C0A00000000B  # larl %r10, 2700
r 26F0=E3A0D0280024  # stg %r10, 40(%r13)
r 26F6=B200D000      # lbear 0(%r13)
r 26FA=EB00D0200071  # lpswey 32(%r13)
r 2700=0A08          # svc 8
r 2702=0707          # nopr %r7
r 2704=C01000000C7B  # larl %r1, 3FFA
r 270A=B200D000      # lbear 0(%r13)
r 270E=EB00D0300071  # lpswey 48(%r13)
r 2714=B20171C8      # stbear 456(%r7)
r 2718=C0B000000007  # larl %r11, 2726
r 271E=C4C80000013D  # lgrl %r12, 2998
r 2724=07FC          # br %r12
r 2726=B20171D0      # stbear 464(%r7)
r 272A=010E          # sam64
r 272C=C0B000000007  # larl %r11, 273A
r 2732=C4C800000137  # lgrl %r12, 29A0
r 2738=07FC          # br %r12
r 273A=B20171D8      # stbear 472(%r7)
r 273E=010E          # sam64
r 2740=C0B000000007  # larl %r11, 274E
r 2746=C4C800000131  # lgrl %r12, 29A8
r 274C=07FC          # br %r12
r 274E=B20171E0      # stbear 480(%r7)
r 2752=010E          # sam64
r 2754=C0B000000007  # larl %r11, 2762
r 275A=C4C80000012B  # lgrl %r12, 29B0
r 2760=07FC          # br %r12
r 2762=B20171E8      # stbear 488(%r7)
r 2766=010E          # sam64
r 2768=C0B000000009  # larl %r11, 277A
r 276E=A5BB0001      # oill %r11, 1
r 2772=C4C800000123  # lgrl %r12, 29B8
r 2778=07FC          # br %r12
r 277A=B20171F0      # stbear 496(%r7)
r 277E=010E          # sam64
r 2780=C0B000000009  # larl %r11, 2792
r 2786=A5BA8000      # oilh %r11, 32768
r 278A=010C          # sam24
r 278C=B200D000      # lbear 0(%r13)
r 2790=0B0B          # bsm %r0, %r11
r 2792=B20171F8      # stbear 504(%r7)
r 2796=010E          # sam64
r 2798=A7590600      # lghi %r5, 1536
r 279C=C0B000000014  # larl %r11, 27C4
r 27A2=A5B28000      # iilh %r11, 32768
r 27A6=50B00804      # st %r11, 2052
r 27AA=E54408000008  # mvhhi 2048, 8
r 27B0=E54408020000  # mvhhi 2050, 0
r 27B6=D70F07F007F0  # xc 2032(16), 2032
r 27BC=C4C800000102  # lgrl %r12, 29C0
r 27C2=07FC          # br %r12
r 27C4=B2017200      # stbear 512(%r7)
r 27C8=010E          # sam64
r 27CA=A7590600      # lghi %r5, 1536
r 27CE=C0B000000014  # larl %r11, 27F6
r 27D4=A5B20000      # iilh %r11, 0
r 27D8=50B00804      # st %r11, 2052
r 27DC=E54408000008  # mvhhi 2048, 8
r 27E2=E54408020000  # mvhhi 2050, 0
r 27E8=D70F07F007F0  # xc 2032(16), 2032
r 27EE=C4C8000000ED  # lgrl %r12, 29C8
r 27F4=07FC          # br %r12
r 27F6=B2017208      # stbear 520(%r7)
r 27FA=010E          # sam64
r 27FC=A7590600      # lghi %r5, 1536
r 2800=C0B000000012  # larl %r11, 2824
r 2806=50B00804      # st %r11, 2052
r 280A=E54408000008  # mvhhi 2048, 8
r 2810=E54408020000  # mvhhi 2050, 0
r 2816=D70F07F007F0  # xc 2032(16), 2032
r 281C=C4C8000000DA  # lgrl %r12, 29D0
r 2822=07FC          # br %r12
r 2824=B2017210      # stbear 528(%r7)
r 2828=010E          # sam64
r 282A=C0900000000C  # larl %r9, 2842
r 2830=A7C92000      # lghi %r12, 8192
r 2834=A7CB7FF0      # aghi %r12, 32752
r 2838=A7CB0010      # aghi %r12, 16
r 283C=B200D000      # lbear 0(%r13)
r 2842=0707          # nopr %r7
r 2844=C0900000000D  # larl %r9, 285E
r 284A=A7C92020      # lghi %r12, 8224
r 284E=A7CB7FF0      # aghi %r12, 32752
r 2852=A7CB0010      # aghi %r12, 16
r 2856=B200D000      # lbear 0(%r13)
r 285A=B200D004      # lbear 4(%r13)
r 285E=0707          # nopr %r7
r 2860=C0900000000D  # larl %r9, 287A
r 2866=A7C92040      # lghi %r12, 8256
r 286A=A7CB7FF0      # aghi %r12, 32752
r 286E=A7CB0010      # aghi %r12, 16
r 2872=B200D000      # lbear 0(%r13)
r 2876=B201D004      # stbear 4(%r13)
r 287A=0707          # nopr %r7
r 287C=C0900000000E  # larl %r9, 2898
r 2882=A7C92060      # lghi %r12, 8288
r 2886=A7CB7FF0      # aghi %r12, 32752
r 288A=A7CB0010      # aghi %r12, 16
r 288E=B200D000      # lbear 0(%r13)
r 2892=EB00D0140071  # lpswey 20(%r13)
r 2898=0707          # nopr %r7
r 289A=A51D0001      # llihl %r1, 1
r 289E=C0900000000D  # larl %r9, 28B8
r 28A4=A7C92080      # lghi %r12, 8320
r 28A8=A7CB7FF0      # aghi %r12, 32752
r 28AC=A7CB0010      # aghi %r12, 16
r 28B0=B200D000      # lbear 0(%r13)
r 28B4=B2001000      # lbear 0(%r1)
r 28B8=0707          # nopr %r7
r 28BA=A51D0001      # llihl %r1, 1
r 28BE=C0900000000D  # larl %r9, 28D8
r 28C4=A7C920A0      # lghi %r12, 8352
r 28C8=A7CB7FF0      # aghi %r12, 32752
r 28CC=A7CB0010      # aghi %r12, 16
r 28D0=B200D000      # lbear 0(%r13)
r 28D4=B2011000      # stbear 0(%r1)
r 28D8=0707          # nopr %r7
r 28DA=C0900000000E  # larl %r9, 28F6
r 28E0=A7C920C0      # lghi %r12, 8384
r 28E4=A7CB7FF0      # aghi %r12, 32752
r 28E8=A7CB0010      # aghi %r12, 16
r 28EC=B200D000      # lbear 0(%r13)
r 28F0=EB00D0400071  # lpswey 64(%r13)
r 28F6=0707          # nopr %r7
r 28F8=C0900000000E  # larl %r9, 2914
r 28FE=A7C920E0      # lghi %r12, 8416
r 2902=A7CB7FF0      # aghi %r12, 32752
r 2906=A7CB0010      # aghi %r12, 16
r 290A=B200D000      # lbear 0(%r13)
r 290E=EB00D1700071  # lpswey 368(%r13)
r 2914=0707          # nopr %r7
r 2916=C0900000000E  # larl %r9, 2932
r 291C=A7C92100      # lghi %r12, 8448
r 2920=A7CB7FF0      # aghi %r12, 32752
r 2924=A7CB0010      # aghi %r12, 16
r 2928=B200D000      # lbear 0(%r13)
r 292C=EB00D1800071  # lpswey 384(%r13)
r 2932=0707          # nopr %r7
r 2934=C0900000000E  # larl %r9, 2950
r 293A=A7C92120      # lghi %r12, 8480
r 293E=A7CB7FF0      # aghi %r12, 32752
r 2942=A7CB0010      # aghi %r12, 16
r 2946=B200D000      # lbear 0(%r13)
r 294A=EB00D1900071  # lpswey 400(%r13)
r 2950=0707          # nopr %r7
r 2952=B2B2D050      # lpswe 80(%r13)
r 2956=B2B2D060      # lpswe 96(%r13)
r 295A=07FA          # br %r10
r 295C=B2B2D010      # lpswe 16(%r13)
r 2960=EB00D0100071  # lpswey 16(%r13)
r 2966=B201C000      # stbear 0(%r12)
r 296A=D207C0080110  # mvc 8(8,%r12), 272
r 2970=D203C010008C  # mvc 16(4,%r12), 140
r 2976=07F9          # br %r9
r 2978=B20107E8      # stbear 2024
r 297C=9508008B      # cli 139, 8
r 2980=A7840005      # je 298A
r 2984=EB0001400071  # lpswey 320
r 298A=D20771C007E8  # mvc 448(8,%r7), 2024
r 2990=C080FFFFFEB9  # larl %r8, 2702
r 2996=07F8          # br %r8
r 299C=0100
r 299E=0100
r 29A4=0100
r 29A6=0108
r 29AC=0100
r 29AE=0110
r 29B4=0100
r 29B6=0118
r 29BC=0100
r 29BE=0120
r 29C4=0100
r 29C6=0128
r 29CC=0100
r 29CE=0140
r 29D4=0100
r 29D6=0FF8
r 29D8=EB00D0100071  # lpswey 16(%r13)
r 29DE=B201D000      # stbear 0(%r13)
r 29E2=B200D000      # lbear 0(%r13)
r 3FFA=0707          # nopr %r7
r 3FFC=0707          # nopr %r7
r 3FFE=C0F4FFFFF38B  # jg 2714
r 1000100=010D          # sam31
r 1000102=B200D000      # lbear 0(%r13)
r 1000106=0B0B          # bsm %r0, %r11
r 1000108=010D          # sam31
r 100010A=B200D000      # lbear 0(%r13)
r 100010E=0CEB          # bassm %r14, %r11
r 1000110=010E          # sam64
r 1000112=B200D000      # lbear 0(%r13)
r 1000116=0B0B          # bsm %r0, %r11
r 1000118=010E          # sam64
r 100011A=B200D000      # lbear 0(%r13)
r 100011E=0CEB          # bassm %r14, %r11
r 1000120=010D          # sam31
r 1000122=B200D000      # lbear 0(%r13)
r 1000126=0B0B          # bsm %r0, %r11
r 1000128=010D          # sam31
r 100012A=B200D000      # lbear 0(%r13)
r 100012E=B2775000      # rp 0(%r5)
r 1000134=0200
r 1000136=01F0
r 1000138=01F8
r 100013A=0707          # nopr %r7
r 100013C=0707          # nopr %r7
r 100013E=0707          # nopr %r7
r 1000140=010D          # sam31
r 1000142=B200D000      # lbear 0(%r13)
r 1000146=B2775000      # rp 0(%r5)
r 100014C=0200
r 100014E=01F0
r 1000150=01F8
r 1000152=0707          # nopr %r7
r 1000154=0707          # nopr %r7
r 1000156=0707          # nopr %r7
r 1000FF8=010D          # sam31
r 1000FFA=B200D000      # lbear 0(%r13)
r 1000FFE=B2775000      # rp 0(%r5)
r 1001004=0200
r 1001006=01F0
r 1001008=01F8
r 7000=1234567812345678
r 7010=00000001800000000000000000000000
r 7020=00010001800000000000000000000000
r 7030=00000001800000000000000000003FFA
r 7040=00080001800000000000000000002000
r 7050=00020001800000000000000000000000
r 7060=00020001800000000000000000000BAD
r 7170=000100018000000000000000000029E2
r 7180=000100018000000000000000000029DE
r 7190=000100018000000000000000000029D8
ostailor null
*Program 2
runtest 2
*Compare
r 8000.8
*Want "BAL" 00000000 00002016
r 8008.8
*Want "BALR" 00000000 0000202C
r 8010.8
*Want "BAS" 00000000 00002040
r 8018.8
*Want "BASR" 00000000 00002056
r 8020.8
*Want "BC" 00000000 0000206A
r 8028.8
*Want "BCR" 00000000 00002080
r 8030.8
*Want "BIC" 00000000 0000209A
r 8038.8
*Want "BCT" 00000000 000020C4
r 8040.8
*Want "BCTR" 00000000 000020EC
r 8048.8
*Want "BCTG" 00000000 00002112
r 8050.8
*Want "BCTGR" 00000000 0000213C
r 8058.8
*Want "BXH" 00000000 0000215E
r 8060.8
*Want "BXHG" 00000000 00002180
r 8068.8
*Want "BXLE" 00000000 000021A4
r 8070.8
*Want "BXLEG" 00000000 000021C6
r 8078.8
*Want "BRC" 00000000 000021DE
r 8080.8
*Want "BRCL" 00000000 000021F4
r 8088.8
*Want "BRCT" 00000000 0000221E
r 8090.8
*Want "BRCTG" 00000000 00002246
r 8098.8
*Want "BRCTH" 00000000 0000226E
r 80A0.8
*Want "BRXH" 00000000 00002292
r 80A8.8
*Want "BRXHG" 00000000 000022B4
r 80B0.8
*Want "BRXLE" 00000000 000022D8
r 80B8.8
*Want "BRXLG" 00000000 000022FA
r 80C0.8
*Want "CRB" 00000000 0000231E
r 80C8.8
*Want "CGRB" 00000000 00002342
r 80D0.8
*Want "CRJ" 00000000 00002366
r 80D8.8
*Want "CGRJ" 00000000 0000238A
r 80E0.8
*Want "CIB" 00000000 000023AE
r 80E8.8
*Want "CGIB" 00000000 000023D2
r 80F0.8
*Want "CIJ" 00000000 000023F6
r 80F8.8
*Want "CGIJ" 00000000 0000241A
r 8100.8
*Want "CLRB" 00000000 0000243E
r 8108.8
*Want "CLGRB" 00000000 00002462
r 8110.8
*Want "CLRJ" 00000000 00002486
r 8118.8
*Want "CLGRJ" 00000000 000024AA
r 8120.8
*Want "CLIB" 00000000 000024CE
r 8128.8
*Want "CLGIB" 00000000 000024F2
r 8130.8
*Want "CLIJ" 00000000 00002516
r 8138.8
*Want "CLGIJ" 00000000 0000253A
r 8140.8
*Want "BRAS" 00000000 00002552
r 8148.8
*Want "BRASL" 00000000 00002568
r 8150.8
*Want "BASSM, same mode" 00000000 00002584
r 8158.8
*Want "BSM, same mode" 00000000 0000259C
r 8160.8
*Want "LPSW" 00000000 000025C4
r 8168.8
*Want "LPSWE" 00000000 000025E2
r 8170.8
*Want "EX of BCR" 00000000 000025FE
r 8178.8
*Want "EXRL of BCR" 00000000 00002614
r 8180.8
*Want "EXRL of LPSWE" 00000000 00002632
r 8188.8
*Want "BRC not taken" 12345678 12345678
r 8190.8
*Want "BCT not taken" 12345678 12345678
r 8198.8
*Want "LBEAR and STBEAR" 12345678 12345678
r 81A0.8
*Want "LPSWEY" 12345678 12345678
r 81A8.8
*Want "LPSWEY, negative displacement" 12345678 12345678
r 81B0.8
*Want "EXRL of LPSWEY" 12345678 12345678
r 81B8.8
*Want "SVC" 12345678 12345678
r 81C0.8
*Want "LPSWEY to the problem state and SVC back" 12345678 12345678
r 81C8.8
*Want "BRCL that crosses a page" 00000000 00003FFE
r 81D0.8
*Want "BSM 31 to 24" 00000000 01000106
r 81D8.8
*Want "BASSM 31 to 24" 00000000 0100010E
r 81E0.8
*Want "BSM 64 to 24" 00000000 01000116
r 81E8.8
*Want "BASSM 64 to 24" 00000000 0100011E
r 81F0.8
*Want "BSM 31 to 64" 00000000 01000126
r 81F8.8
*Want "BSM 24 to 31 (low code)" 00000000 00002790
r 8200.8
*Want "RP 31 to 31" 00000000 0100012E
r 8208.8
*Want "RP 31 to 24" 00000000 01000146
r 8210.8
*Want "RP 31 to 24 that crosses a page" 00000000 01000FFE
r A000.8
*Want "operation exception: BEAR" 12345678 12345678
r A008.8
*Want "operation exception: location 110" 12345678 12345678
r A012.2
*Want "operation exception: code" 0001
r A020.8
*Want "LBEAR, not a doubleword boundary: BEAR" 12345678 12345678
r A028.8
*Want "LBEAR, not a doubleword boundary: location 110" 12345678 12345678
r A032.2
*Want "LBEAR, not a doubleword boundary: code" 0006
r A040.8
*Want "STBEAR, not a doubleword boundary: BEAR" 12345678 12345678
r A048.8
*Want "STBEAR, not a doubleword boundary: location 110" 12345678 12345678
r A052.2
*Want "STBEAR, not a doubleword boundary: code" 0006
r A060.8
*Want "LPSWEY, not a doubleword boundary: BEAR" 12345678 12345678
r A068.8
*Want "LPSWEY, not a doubleword boundary: location 110" 12345678 12345678
r A072.2
*Want "LPSWEY, not a doubleword boundary: code" 0006
r A080.8
*Want "LBEAR outside main storage: BEAR" 12345678 12345678
r A088.8
*Want "LBEAR outside main storage: location 110" 12345678 12345678
r A092.2
*Want "LBEAR outside main storage: code" 0005
r A0A0.8
*Want "STBEAR outside main storage: BEAR" 12345678 12345678
r A0A8.8
*Want "STBEAR outside main storage: location 110" 12345678 12345678
r A0B2.2
*Want "STBEAR outside main storage: code" 0005
r A0C0.8
*Want "LPSWEY, bit 12 of the new PSW is one: BEAR" 12345678 12345678
r A0C8.8
*Want "LPSWEY, bit 12 of the new PSW is one: location 110" 12345678 12345678
r A0D2.2
*Want "LPSWEY, bit 12 of the new PSW is one: code" 0006
r A0E0.8
*Want "LBEAR in the problem state: BEAR" 12345678 12345678
r A0E8.8
*Want "LBEAR in the problem state: location 110" 12345678 12345678
r A0F2.2
*Want "LBEAR in the problem state: code" 0002
r A100.8
*Want "STBEAR in the problem state: BEAR" 12345678 12345678
r A108.8
*Want "STBEAR in the problem state: location 110" 12345678 12345678
r A112.2
*Want "STBEAR in the problem state: code" 0002
r A120.8
*Want "LPSWEY in the problem state: BEAR" 12345678 12345678
r A128.8
*Want "LPSWEY in the problem state: location 110" 12345678 12345678
r A132.2
*Want "LPSWEY in the problem state: code" 0002
*Done

mainsize 1

*Testcase BEAR after PC, PR, PT, PTI, BAKR, BSA, BSG, TRAP2 and TRAP4
sysclear
archlvl z/Arch
mainsize 32M
facility enable 193
r 1A0=00000001800000000000000000002000
r 1C0=00000001800000000000000000002522
r 1D0=0002000180000000000000000000DEAD
r 2000=A57F8000      # llill %r7, 32768
r 2004=A5DF7000      # llill %r13, 28672
r 2008=A56F7100      # llill %r6, 28928
r 200C=EB1F6008002F  # lctlg %c1, %c15, 8(%r6)
r 2012=C01000000008  # larl %r1, 2022
r 2018=E310D0380024  # stg %r1, 56(%r13)
r 201E=B2B2D030      # lpswe 48(%r13)
r 2022=C0A00000000B  # larl %r10, 2038
r 2028=A7990000      # lghi %r9, 0
r 202C=B200D000      # lbear 0(%r13)
r 2030=B240009A      # bakr %r9, %r10
r 2034=A7F40264      # j 24FC
r 2038=B2017000      # stbear 0(%r7)
r 203C=EBFF6078002F  # lctlg %c15, %c15, 120(%r6)
r 2042=C0A00000000C  # larl %r10, 205A
r 2048=A7990000      # lghi %r9, 0
r 204C=B200D000      # lbear 0(%r13)
r 2050=C60000000258  # exrl 0, 2500
r 2056=A7F40253      # j 24FC
r 205A=B2017008      # stbear 8(%r7)
r 205E=EBFF6078002F  # lctlg %c15, %c15, 120(%r6)
r 2064=C0A000000009  # larl %r10, 2076
r 206A=A7990000      # lghi %r9, 0
r 206E=B200D000      # lbear 0(%r13)
r 2072=B2400090      # bakr %r9, %r0
r 2076=B2017010      # stbear 16(%r7)
r 207A=EBFF6078002F  # lctlg %c15, %c15, 120(%r6)
r 2080=C0A00000000C  # larl %r10, 2098
r 2086=A5AB0001      # oill %r10, 1
r 208A=B24000A0      # bakr %r10, %r0
r 208E=B200D000      # lbear 0(%r13)
r 2092=0101          # pr
r 2094=A7F40234      # j 24FC
r 2098=B2017018      # stbear 24(%r7)
r 209C=C0A00000000E  # larl %r10, 20B8
r 20A2=A5AB0001      # oill %r10, 1
r 20A6=B24000A0      # bakr %r10, %r0
r 20AA=B200D000      # lbear 0(%r13)
r 20AE=C6000000022B  # exrl 0, 2504
r 20B4=A7F40224      # j 24FC
r 20B8=B2017020      # stbear 32(%r7)
r 20BC=C0A000000009  # larl %r10, 20CE
r 20C2=B24000A0      # bakr %r10, %r0
r 20C6=C4C800000235  # lgrl %r12, 2530
r 20CC=07FC          # br %r12
r 20CE=B2017028      # stbear 40(%r7)
r 20D2=010E          # sam64
r 20D4=C0A000000009  # larl %r10, 20E6
r 20DA=B24000A0      # bakr %r10, %r0
r 20DE=C4C80000022D  # lgrl %r12, 2538
r 20E4=07FC          # br %r12
r 20E6=B2017030      # stbear 48(%r7)
r 20EA=010E          # sam64
r 20EC=B200D000      # lbear 0(%r13)
r 20F0=B2180000      # pc 0
r 20F4=B2017040      # stbear 64(%r7)
r 20F8=A7F40007      # j 2106
r 20FC=B2017038      # stbear 56(%r7)
r 2100=B200D000      # lbear 0(%r13)
r 2104=0101          # pr
r 2106=010E          # sam64
r 2108=B200D000      # lbear 0(%r13)
r 210C=B2180001      # pc 1
r 2110=B2017050      # stbear 80(%r7)
r 2114=A7F40007      # j 2122
r 2118=B2017048      # stbear 72(%r7)
r 211C=B200D000      # lbear 0(%r13)
r 2120=0101          # pr
r 2122=010E          # sam64
r 2124=B200D000      # lbear 0(%r13)
r 2128=C600000001EF  # exrl 0, 2506
r 212E=B2017060      # stbear 96(%r7)
r 2132=A7F40007      # j 2140
r 2136=B2017058      # stbear 88(%r7)
r 213A=B200D000      # lbear 0(%r13)
r 213E=0101          # pr
r 2140=010E          # sam64
r 2142=B200D000      # lbear 0(%r13)
r 2146=B2180003      # pc 3
r 214A=B2017070      # stbear 112(%r7)
r 214E=A7F40007      # j 215C
r 2152=B2017068      # stbear 104(%r7)
r 2156=B200D000      # lbear 0(%r13)
r 215A=0101          # pr
r 215C=010E          # sam64
r 215E=C0B00000000C  # larl %r11, 2176
r 2164=C4C8000001EE  # lgrl %r12, 2540
r 216A=07FC          # br %r12
r 216C=B2017078      # stbear 120(%r7)
r 2170=B200D000      # lbear 0(%r13)
r 2174=0101          # pr
r 2176=010E          # sam64
r 2178=C0B00000000C  # larl %r11, 2190
r 217E=C4C8000001E5  # lgrl %r12, 2548
r 2184=07FC          # br %r12
r 2186=B2017088      # stbear 136(%r7)
r 218A=B200D000      # lbear 0(%r13)
r 218E=0101          # pr
r 2190=010E          # sam64
r 2192=C0B00000000C  # larl %r11, 21AA
r 2198=C4C8000001DC  # lgrl %r12, 2550
r 219E=07FC          # br %r12
r 21A0=B2017098      # stbear 152(%r7)
r 21A4=B200D000      # lbear 0(%r13)
r 21A8=0101          # pr
r 21AA=010E          # sam64
r 21AC=B200D000      # lbear 0(%r13)
r 21B0=B2180007      # pc 7
r 21B4=A7F401A4      # j 24FC
r 21B8=B20170A8      # stbear 168(%r7)
r 21BC=010E          # sam64
r 21BE=C4C8000001CD  # lgrl %r12, 2558
r 21C4=07FC          # br %r12
r 21C6=B20170B0      # stbear 176(%r7)
r 21CA=010E          # sam64
r 21CC=C0A00000000D  # larl %r10, 21E6
r 21D2=A53EFFFF      # llilh %r3, 65535
r 21D6=A53B0001      # oill %r3, 1
r 21DA=B200D000      # lbear 0(%r13)
r 21DE=B228003A      # pt %r3, %r10
r 21E2=A7F4018D      # j 24FC
r 21E6=B20170B8      # stbear 184(%r7)
r 21EA=C0A00000000D  # larl %r10, 2204
r 21F0=A53EFFFF      # llilh %r3, 65535
r 21F4=A53B0002      # oill %r3, 2
r 21F8=B200D000      # lbear 0(%r13)
r 21FC=B228003A      # pt %r3, %r10
r 2200=A7F4017E      # j 24FC
r 2204=B20170C0      # stbear 192(%r7)
r 2208=C0A00000000D  # larl %r10, 2222
r 220E=A53EFFFF      # llilh %r3, 65535
r 2212=A53B0001      # oill %r3, 1
r 2216=B200D000      # lbear 0(%r13)
r 221A=B228003A      # pt %r3, %r10
r 221E=A7F4016F      # j 24FC
r 2222=B20170C8      # stbear 200(%r7)
r 2226=C0A00000000E  # larl %r10, 2242
r 222C=A53EFFFF      # llilh %r3, 65535
r 2230=A53B0001      # oill %r3, 1
r 2234=B200D000      # lbear 0(%r13)
r 2238=C60000000169  # exrl 0, 250A
r 223E=A7F4015F      # j 24FC
r 2242=B20170D0      # stbear 208(%r7)
r 2246=C0A00000000B  # larl %r10, 225C
r 224C=A53EFFFF      # llilh %r3, 65535
r 2250=A53B0001      # oill %r3, 1
r 2254=C4C800000186  # lgrl %r12, 2560
r 225A=07FC          # br %r12
r 225C=B20170D8      # stbear 216(%r7)
r 2260=010E          # sam64
r 2262=C0A00000000D  # larl %r10, 227C
r 2268=A53EFFFF      # llilh %r3, 65535
r 226C=A53B0001      # oill %r3, 1
r 2270=B200D000      # lbear 0(%r13)
r 2274=B99E003A      # pti %r3, %r10
r 2278=A7F40142      # j 24FC
r 227C=B20170E0      # stbear 224(%r7)
r 2280=C0A00000000D  # larl %r10, 229A
r 2286=A53EFFFF      # llilh %r3, 65535
r 228A=A53B0002      # oill %r3, 2
r 228E=B200D000      # lbear 0(%r13)
r 2292=B99E003A      # pti %r3, %r10
r 2296=A7F40133      # j 24FC
r 229A=B20170E8      # stbear 232(%r7)
r 229E=C0A00000000D  # larl %r10, 22B8
r 22A4=A53EFFFF      # llilh %r3, 65535
r 22A8=A53B0001      # oill %r3, 1
r 22AC=B200D000      # lbear 0(%r13)
r 22B0=B99E003A      # pti %r3, %r10
r 22B4=A7F40124      # j 24FC
r 22B8=B20170F0      # stbear 240(%r7)
r 22BC=C0A00000000E  # larl %r10, 22D8
r 22C2=A53EFFFF      # llilh %r3, 65535
r 22C6=A53B0001      # oill %r3, 1
r 22CA=B200D000      # lbear 0(%r13)
r 22CE=C60000000120  # exrl 0, 250E
r 22D4=A7F40114      # j 24FC
r 22D8=B20170F8      # stbear 248(%r7)
r 22DC=C0A00000000B  # larl %r10, 22F2
r 22E2=A53EFFFF      # llilh %r3, 65535
r 22E6=A53B0001      # oill %r3, 1
r 22EA=C4C80000013F  # lgrl %r12, 2568
r 22F0=07FC          # br %r12
r 22F2=B2017100      # stbear 256(%r7)
r 22F6=010E          # sam64
r 22F8=C0A00000000D  # larl %r10, 2312
r 22FE=A7990000      # lghi %r9, 0
r 2302=B24E00A9      # sar %a10, %r9
r 2306=B200D000      # lbear 0(%r13)
r 230A=B258009A      # bsg %r9, %r10
r 230E=A7F400F7      # j 24FC
r 2312=B2017108      # stbear 264(%r7)
r 2316=010E          # sam64
r 2318=C0A00000000D  # larl %r10, 2332
r 231E=A7990001      # lghi %r9, 1
r 2322=B24E00A9      # sar %a10, %r9
r 2326=B200D000      # lbear 0(%r13)
r 232A=B258009A      # bsg %r9, %r10
r 232E=A7F400E7      # j 24FC
r 2332=B2017110      # stbear 272(%r7)
r 2336=010E          # sam64
r 2338=C0A00000000E  # larl %r10, 2354
r 233E=A7990000      # lghi %r9, 0
r 2342=B24E00A9      # sar %a10, %r9
r 2346=B200D000      # lbear 0(%r13)
r 234A=C600000000E4  # exrl 0, 2512
r 2350=A7F400D6      # j 24FC
r 2354=B2017118      # stbear 280(%r7)
r 2358=010E          # sam64
r 235A=C0A00000000B  # larl %r10, 2370
r 2360=A7990000      # lghi %r9, 0
r 2364=B24E00A9      # sar %a10, %r9
r 2368=C4C800000104  # lgrl %r12, 2570
r 236E=07FC          # br %r12
r 2370=B2017120      # stbear 288(%r7)
r 2374=010E          # sam64
r 2376=C0A00000000D  # larl %r10, 2390
r 237C=A53EFFFF      # llilh %r3, 65535
r 2380=B200D000      # lbear 0(%r13)
r 2384=B25A003A      # bsa %r3, %r10
r 2388=B2017130      # stbear 304(%r7)
r 238C=A7F40005      # j 2396
r 2390=0A09          # svc 9
r 2392=B25A0090      # bsa %r9, %r0
r 2396=0707          # nopr %r7
r 2398=D207712807E8  # mvc 296(8,%r7), 2024
r 239E=C0A000000010  # larl %r10, 23BE
r 23A4=A53EFFFF      # llilh %r3, 65535
r 23A8=C4C8000000E8  # lgrl %r12, 2578
r 23AE=010C          # sam24
r 23B0=B25A003A      # bsa %r3, %r10
r 23B4=B2017138      # stbear 312(%r7)
r 23B8=010E          # sam64
r 23BA=A7F40004      # j 23C2
r 23BE=010D          # sam31
r 23C0=07FC          # br %r12
r 23C2=0707          # nopr %r7
r 23C4=C0A00000000C  # larl %r10, 23DC
r 23CA=C0B00000000C  # larl %r11, 23E2
r 23D0=A53EFFFF      # llilh %r3, 65535
r 23D4=C4C8000000D6  # lgrl %r12, 2580
r 23DA=07FC          # br %r12
r 23DC=0A09          # svc 9
r 23DE=B25A0000      # bsa %r0, %r0
r 23E2=010E          # sam64
r 23E4=D207714007E8  # mvc 320(8,%r7), 2024
r 23EA=C0B00000000B  # larl %r11, 2400
r 23F0=41C07148      # la %r12, 328(%r7)
r 23F4=010E          # sam64
r 23F6=B200D000      # lbear 0(%r13)
r 23FA=01FF          # trap2
r 23FC=A7F40080      # j 24FC
r 2400=010E          # sam64
r 2402=C0B00000000C  # larl %r11, 241A
r 2408=41C07150      # la %r12, 336(%r7)
r 240C=010E          # sam64
r 240E=B200D000      # lbear 0(%r13)
r 2412=B2FF7000      # trap4 0(%r7)
r 2416=A7F40073      # j 24FC
r 241A=010E          # sam64
r 241C=C0B00000000B  # larl %r11, 2432
r 2422=41C07158      # la %r12, 344(%r7)
r 2426=010D          # sam31
r 2428=B200D000      # lbear 0(%r13)
r 242C=01FF          # trap2
r 242E=A7F40067      # j 24FC
r 2432=010E          # sam64
r 2434=C0B00000000C  # larl %r11, 244C
r 243A=41C07160      # la %r12, 352(%r7)
r 243E=010D          # sam31
r 2440=B200D000      # lbear 0(%r13)
r 2444=B2FF7000      # trap4 0(%r7)
r 2448=A7F4005A      # j 24FC
r 244C=010E          # sam64
r 244E=C0B00000000B  # larl %r11, 2464
r 2454=41C07168      # la %r12, 360(%r7)
r 2458=010C          # sam24
r 245A=B200D000      # lbear 0(%r13)
r 245E=01FF          # trap2
r 2460=A7F4004E      # j 24FC
r 2464=010E          # sam64
r 2466=C0B00000000C  # larl %r11, 247E
r 246C=41C07170      # la %r12, 368(%r7)
r 2470=010C          # sam24
r 2472=B200D000      # lbear 0(%r13)
r 2476=B2FF7000      # trap4 0(%r7)
r 247A=A7F40041      # j 24FC
r 247E=010E          # sam64
r 2480=C0B00000000D  # larl %r11, 249A
r 2486=41C07178      # la %r12, 376(%r7)
r 248A=010E          # sam64
r 248C=B200D000      # lbear 0(%r13)
r 2490=C60000000043  # exrl 0, 2516
r 2496=A7F40033      # j 24FC
r 249A=010E          # sam64
r 249C=C0B00000000D  # larl %r11, 24B6
r 24A2=41C07180      # la %r12, 384(%r7)
r 24A6=010E          # sam64
r 24A8=B200D000      # lbear 0(%r13)
r 24AC=C60000000036  # exrl 0, 2518
r 24B2=A7F40025      # j 24FC
r 24B6=010E          # sam64
r 24B8=C0B000000007  # larl %r11, 24C6
r 24BE=C4C800000065  # lgrl %r12, 2588
r 24C4=07FC          # br %r12
r 24C6=010E          # sam64
r 24C8=C0B000000007  # larl %r11, 24D6
r 24CE=C4C800000061  # lgrl %r12, 2590
r 24D4=07FC          # br %r12
r 24D6=010E          # sam64
r 24D8=C0B000000007  # larl %r11, 24E6
r 24DE=C4C80000005D  # lgrl %r12, 2598
r 24E4=07FC          # br %r12
r 24E6=010E          # sam64
r 24E8=C0B000000007  # larl %r11, 24F6
r 24EE=C4C800000059  # lgrl %r12, 25A0
r 24F4=07FC          # br %r12
r 24F6=010E          # sam64
r 24F8=B2B2D060      # lpswe 96(%r13)
r 24FC=B2B2D070      # lpswe 112(%r13)
r 2500=B240009A      # bakr %r9, %r10
r 2504=0101          # pr
r 2506=B2180002      # pc 2
r 250A=B228003A      # pt %r3, %r10
r 250E=B99E003A      # pti %r3, %r10
r 2512=B258009A      # bsg %r9, %r10
r 2516=01FF          # trap2
r 2518=B2FF7000      # trap4 0(%r7)
r 251C=B201C000      # stbear 0(%r12)
r 2520=07FB          # br %r11
r 2522=B20107E8      # stbear 2024
r 2526=B200D000      # lbear 0(%r13)
r 252A=EB0001400071  # lpswey 320
r 2534=0100
r 2536=0100
r 253C=0100
r 253E=0108
r 2544=0100
r 2546=0110
r 254C=0100
r 254E=0120
r 2554=0100
r 2556=0130
r 255C=0100
r 255E=0140
r 2564=0100
r 2566=0150
r 256C=0100
r 256E=0160
r 2574=0100
r 2576=0170
r 257C=0100
r 257E=0180
r 2584=0100
r 2586=0188
r 258C=0100
r 258E=0198
r 2594=0100
r 2596=01A8
r 259C=0100
r 259E=01B8
r 25A4=0100
r 25A6=01C8
r 1000100=010E          # sam64
r 1000102=B200D000      # lbear 0(%r13)
r 1000106=0101          # pr
r 1000108=010D          # sam31
r 100010A=B200D000      # lbear 0(%r13)
r 100010E=0101          # pr
r 1000110=010E          # sam64
r 1000112=B200D000      # lbear 0(%r13)
r 1000116=B2180004      # pc 4
r 100011A=B2017080      # stbear 128(%r7)
r 100011E=07FB          # br %r11
r 1000120=010D          # sam31
r 1000122=B200D000      # lbear 0(%r13)
r 1000126=B2180005      # pc 5
r 100012A=B2017090      # stbear 144(%r7)
r 100012E=07FB          # br %r11
r 1000130=010E          # sam64
r 1000132=B200D000      # lbear 0(%r13)
r 1000136=B2180006      # pc 6
r 100013A=B20170A0      # stbear 160(%r7)
r 100013E=07FB          # br %r11
r 1000140=010D          # sam31
r 1000142=B200D000      # lbear 0(%r13)
r 1000146=B2180008      # pc 8
r 100014A=0707          # nopr %r7
r 100014C=0707          # nopr %r7
r 100014E=0707          # nopr %r7
r 1000150=010D          # sam31
r 1000152=B200D000      # lbear 0(%r13)
r 1000156=B228003A      # pt %r3, %r10
r 100015A=0707          # nopr %r7
r 100015C=0707          # nopr %r7
r 100015E=0707          # nopr %r7
r 1000160=010D          # sam31
r 1000162=B200D000      # lbear 0(%r13)
r 1000166=B99E003A      # pti %r3, %r10
r 100016A=0707          # nopr %r7
r 100016C=0707          # nopr %r7
r 100016E=0707          # nopr %r7
r 1000170=010D          # sam31
r 1000172=B200D000      # lbear 0(%r13)
r 1000176=B258009A      # bsg %r9, %r10
r 100017A=0707          # nopr %r7
r 100017C=0707          # nopr %r7
r 100017E=0707          # nopr %r7
r 1000180=0A09          # svc 9
r 1000182=B25A0000      # bsa %r0, %r0
r 1000186=0707          # nopr %r7
r 1000188=010D          # sam31
r 100018A=B200D000      # lbear 0(%r13)
r 100018E=B25A003A      # bsa %r3, %r10
r 1000192=07FB          # br %r11
r 1000194=0707          # nopr %r7
r 1000196=0707          # nopr %r7
r 1000198=010E          # sam64
r 100019A=41C07188      # la %r12, 392(%r7)
r 100019E=B200D000      # lbear 0(%r13)
r 10001A2=01FF          # trap2
r 10001A4=0707          # nopr %r7
r 10001A6=0707          # nopr %r7
r 10001A8=010E          # sam64
r 10001AA=41C07190      # la %r12, 400(%r7)
r 10001AE=B200D000      # lbear 0(%r13)
r 10001B2=B2FF7000      # trap4 0(%r7)
r 10001B6=0707          # nopr %r7
r 10001B8=010D          # sam31
r 10001BA=41C07198      # la %r12, 408(%r7)
r 10001BE=B200D000      # lbear 0(%r13)
r 10001C2=01FF          # trap2
r 10001C4=0707          # nopr %r7
r 10001C6=0707          # nopr %r7
r 10001C8=010D          # sam31
r 10001CA=41C071A0      # la %r12, 416(%r7)
r 10001CE=B200D000      # lbear 0(%r13)
r 10001D2=B2FF7000      # trap4 0(%r7)
r 10001D6=0707          # nopr %r7
r 7000=1234567812345678
r 7030=0400000180000000
r 7060=00020001800000000000000000000000
r 7070=00020001800000000000000000000BAD
r 7108=0000000000000020
r 7110=0000000000010010
r 7118=00000000FFFF0001
r 7120=0000000000000001
r 7128=0000000000011440
r 7138=0000000000000020
r 7168=0000000000000020
r 7170=0000000000080011
r 7178=0000000000012008
r 10000=0001144000011500
r 1002C=00010801
r 11000=00011400
r 11440=0001160000000000000000000000002000000000000000008001020000000000
r 11480=0001160000000000000000000000002000000000000000008001020000000000
r 11500=0001160000000000000000000000022000000000000000008001020000000000
r 11600=FFFFFFFF
r 10200=0001043F
r 12008=09000E0000000000
r 10800=00040000
r 1080C=00010900
r 10814=0000251C
r 10400=00000000000020FCFFFF0000FFFF0000C0000000000000000000000000000000
r 10420=0000000080002118FFFF0000FFFF000080000000000000000000000000000000
r 10440=0000000000002136FFFF0000FFFF0000C0000000000000000000000000000000
r 10460=0000000000002152FFFF0002FFFF0000C0000000000114800000000000000000
r 10480=000000000000216CFFFF0000FFFF000080000000000000000000000000000000
r 104A0=0000000000002186FFFF0000FFFF000080000000000000000000000000000000
r 104C0=00000000000021A0FFFF0002FFFF000080000000000114800000000000000000
r 104E0=00000000000021B8FFFF0000FFFF000040000000000000000000000000000000
r 10500=00000000000021C6FFFF0000FFFF000000000000000000000000000000000000
ostailor null
runtest 2
*Compare
r 8000.8
*Want "BAKR" 00000000 00002030
r 8008.8
*Want "EXRL of BAKR" 00000000 00002050
r 8010.8
*Want "BAKR without branch" 12345678 12345678
r 8018.8
*Want "PR, BAKR entry" 00000000 00002092
r 8020.8
*Want "EXRL of PR" 00000000 000020AE
r 8028.8
*Want "PR 64 to 24, BAKR entry" 00000000 01000106
r 8030.8
*Want "PR 31 to 24, BAKR entry" 00000000 0100010E
r 8038.8
*Want "stacking PC, 64 to 64" 00000000 000020F0
r 8040.8
*Want "PR after the stacking PC, 64 to 64" 00000000 00002104
r 8048.8
*Want "stacking PC, 64 to 31" 00000000 0000210C
r 8050.8
*Want "PR after the stacking PC, 64 to 31" 00000000 00002120
r 8058.8
*Want "stacking PC, through EXRL" 00000000 00002128
r 8060.8
*Want "PR after the stacking PC, through EXRL" 00000000 0000213E
r 8068.8
*Want "stacking PC, space switch" 00000000 00002146
r 8070.8
*Want "PR after the stacking PC, space switch" 00000000 0000215A
r 8078.8
*Want "stacking PC, high 64 to 24" 00000000 01000116
r 8080.8
*Want "PR after the stacking PC, high 64 to 24" 00000000 00002174
r 8088.8
*Want "stacking PC, high 31 to 24" 00000000 01000126
r 8090.8
*Want "PR after the stacking PC, high 31 to 24" 00000000 0000218E
r 8098.8
*Want "stacking PC, high 64 to 24, space switch" 00000000 01000136
r 80A0.8
*Want "PR after the stacking PC, high 64 to 24, space switch" 00000000 000021A8
r 80A8.8
*Want "basic PC, 64 to 64" 00000000 000021B0
r 80B0.8
*Want "basic PC, high 31 to 24" 00000000 01000146
r 80B8.8
*Want "PT" 00000000 000021DE
r 80C0.8
*Want "PT to ASN 2" 00000000 000021FC
r 80C8.8
*Want "PT back to ASN 1" 00000000 0000221A
r 80D0.8
*Want "EXRL of PT" 00000000 00002238
r 80D8.8
*Want "PT 31 to 24" 00000000 01000156
r 80E0.8
*Want "PTI" 00000000 00002274
r 80E8.8
*Want "PTI to ASN 2" 00000000 00002292
r 80F0.8
*Want "PTI back to ASN 1" 00000000 000022B0
r 80F8.8
*Want "EXRL of PTI" 00000000 000022CE
r 8100.8
*Want "PTI 31 to 24" 00000000 01000166
r 8108.8
*Want "BSG to the base space" 00000000 0000230A
r 8110.8
*Want "BSG to the subspace" 00000000 0000232A
r 8118.8
*Want "EXRL of BSG" 00000000 0000234A
r 8120.8
*Want "BSG 31 to 24" 00000000 01000176
r 8128.8
*Want "BSA, base authority, 64" 00000000 00002384
r 8130.8
*Want "BSA, reduced authority, 64" 00000000 00002392
r 8138.8
*Want "BSA, reduced authority, 31 to 24" 00000000 01000182
r 8140.8
*Want "BSA, base authority, 31 to 24" 00000000 0100018E
r 8148.8
*Want "TRAP2, 64-bit" 00000000 000023FA
r 8150.8
*Want "TRAP4, 64-bit" 00000000 00002412
r 8158.8
*Want "TRAP2, 31-bit" 00000000 0000242C
r 8160.8
*Want "TRAP4, 31-bit" 00000000 00002444
r 8168.8
*Want "TRAP2, 24-bit" 00000000 0000245E
r 8170.8
*Want "TRAP4, 24-bit" 00000000 00002476
r 8178.8
*Want "EXRL of TRAP2" 00000000 00002490
r 8180.8
*Want "EXRL of TRAP4" 00000000 000024AC
r 8188.8
*Want "TRAP2 above 16 MB, 64-bit" 00000000 010001A2
r 8190.8
*Want "TRAP4 above 16 MB, 64-bit" 00000000 010001B2
r 8198.8
*Want "TRAP2 above 16 MB, 31-bit" 00000000 010001C2
r 81A0.8
*Want "TRAP4 above 16 MB, 31-bit" 00000000 010001D2
*Done

sysclear
archlvl z/Arch
mainsize 1

*Testcase BEAR after reset, in the store status and in the machine-check interruption
*
* CPU 1 stores its status at 0 and at 7000 (BEAR at 1338 and 7138); a channel
* report then interrupts CPU 0, with bit 37 of the interruption code set.
*
sysclear
archlvl z/Arch
mainsize 2
numcpu 2
facility enable 193
r 1A0=00000001800000000000000000000200
r 1D0=00000001800000000000000000000400
r 1E0=00000001800000000000000000000300
r 200=B2010900      # stbear 2304
r 204=A7390001      # lghi %r3, 1
r 208=AE030009      # sigp %r0, %r3, 9
r 20C=A7197000      # lghi %r1, 28672
r 210=AE03000E      # sigp %r0, %r3, 14
r 214=A774FFFE      # jne 210
r 218=EBEE0920002F  # lctlg %c14, %c14, 2336
r 21E=A7691000      # lghi %r6, 4096
r 222=D20709106338  # mvc 2320(8), 824(%r6)
r 228=D70763386338  # xc 824(8,%r6), 824(%r6)
r 22E=B2000928      # lbear 2344
r 232=EB0009300071  # lpswey 2352
r 300=B2010918      # stbear 2328
r 304=B2B20940      # lpswe 2368
r 380=A7190000      # lghi %r1, 0
r 384=C09000000005  # larl %r9, 38E
r 38A=B2000928      # lbear 2344
r 38E=C09000000005  # larl %r9, 398
r 394=B2010950      # stbear 2384
r 398=C09000000006  # larl %r9, 3A4
r 39E=EB0009300071  # lpswey 2352
r 3A4=B2B20940      # lpswe 2368
r 400=E320008C0004  # lg %r2, 140
r 406=E32019600024  # stg %r2, 2400(%r1)
r 40C=A71B0008      # aghi %r1, 8
r 410=07F9          # br %r9
r 920=00000000100000001234567812345678 # CR14: channel report mask; dummy BEAR
r 930=00060001800000000000000000000000 # enabled wait: machine check, I/O
r 940=00020001800000000000000000000000
attach 0777 3505
runtest 1
*Compare
r 900.8
*Want "BEAR after reset" 00000000 00000001
r 910.8
*Want "stop and store status" 00000000 00000001
r 7138.8
*Want "store status at address" 00000000 00000001
r 918.8
*Want "BEAR in the machine-check handler" 12345678 12345678
r 1338.8
*Want "machine-check save area" 12345678 12345678
r E8.8
*Want "machine-check interruption code" 00400F1D 443B0000
*Done

detach 0777
numcpu 1

*Testcase LBEAR, STBEAR and LPSWEY with the facility disabled
sysclear
archlvl z/Arch
facility disable 193
r 1A0=00000001800000000000000000000380
r 1D0=00000001800000000000000000000400
r 1E0=00000001800000000000000000000300
r 200=B2010900      # stbear 2304
r 204=A7390001      # lghi %r3, 1
r 208=AE030009      # sigp %r0, %r3, 9
r 20C=A7197000      # lghi %r1, 28672
r 210=AE03000E      # sigp %r0, %r3, 14
r 214=A774FFFE      # jne 210
r 218=EBEE0920002F  # lctlg %c14, %c14, 2336
r 21E=A7691000      # lghi %r6, 4096
r 222=D20709106338  # mvc 2320(8), 824(%r6)
r 228=D70763386338  # xc 824(8,%r6), 824(%r6)
r 22E=B2000928      # lbear 2344
r 232=EB0009300071  # lpswey 2352
r 300=B2010918      # stbear 2328
r 304=B2B20940      # lpswe 2368
r 380=A7190000      # lghi %r1, 0
r 384=C09000000005  # larl %r9, 38E
r 38A=B2000928      # lbear 2344
r 38E=C09000000005  # larl %r9, 398
r 394=B2010950      # stbear 2384
r 398=C09000000006  # larl %r9, 3A4
r 39E=EB0009300071  # lpswey 2352
r 3A4=B2B20940      # lpswe 2368
r 400=E320008C0004  # lg %r2, 140
r 406=E32019600024  # stg %r2, 2400(%r1)
r 40C=A71B0008      # aghi %r1, 8
r 410=07F9          # br %r9
r 920=00000000100000001234567812345678 # CR14: channel report mask; dummy BEAR
r 930=00060001800000000000000000000000 # enabled wait: machine check, I/O
r 940=00020001800000000000000000000000
*Program 1
runtest 1
*Compare
r 960.10
*Want "operation exceptions" 00040001 00000000 00040001 00000000
r 970.8
*Want "operation exception" 00060001 00000000
*Done

sysclear
archlvl z/Arch
facility enable 193
mainsize 1
