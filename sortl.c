/* SORTL.C      (C) and others 2026                                  */
/*              z/Architecture SORT LISTS                            */
/*                                                                   */
/*   Released under "The Q Public License Version 1"                 */
/*   (http://www.hercules-390.org/herclic.html) as modifications to  */
/*   Hercules.                                                       */

/*-------------------------------------------------------------------*/
/* B938 SORTL, Enhanced-Sort Facility (bit 150).                     */
/* Reference: z/Architecture Principles of Operation, SA22-7832-13,  */
/* pages 26-96 to 26-120.                                            */
/*-------------------------------------------------------------------*/

#include "hstdinc.h"

#define _SORTL_C_
#define _HENGINE_DLL_

#include "hercules.h"
#include "opcode.h"
#include "inline.h"

#if defined( FEATURE_150_ENH_SORT_FACILITY )

#if !defined( SORTL_ARCH_INDEPENDENT )
#define SORTL_ARCH_INDEPENDENT

#define SORTL_FC_QAF        0           /* Query available functions */
#define SORTL_FC_SFLR       1           /* Sort fixed-length records */
#define SORTL_FC_SVLR       2           /* Sort variable-length recs */

#define SORTL_MM            0x80        /* Merge mode, in register 0 */

#define SORTL_SIZES         0x38        /* 32, 64 and 128 lists      */

#endif /* !defined( SORTL_ARCH_INDEPENDENT ) */

/*-------------------------------------------------------------------*/
/* Function code 0: query available functions                        */
/*-------------------------------------------------------------------*/
static void ARCH_DEP( sortl_qaf )( REGS* regs )
{
    BYTE  pb[32] = {0};

    pb[ 0] = 0xE0;                      /* Functions 0, 1 and 2      */
    pb[16] = SORTL_SIZES;
    pb[24] = 0x80;                      /* Parameter block format 0  */
    ARCH_DEP( vstorec )( pb, sizeof( pb ) - 1,
                         GR_A( 1, regs ) & ADDRESS_MAXWRAP( regs ), 1, regs );
    regs->psw.cc = 0;
}

/*-------------------------------------------------------------------*/
/* B938 SORTL - Sort Lists                                     [RRE] */
/*-------------------------------------------------------------------*/
DEF_INST( sort_lists )
{
    int   r1, r2;                       /* Values of R fields        */
    int   fc;                           /* Function code             */
    bool  mm;                           /* Merge mode                */

    RRE( inst, regs, r1, r2 );

    TXFC_INSTR_CHECK( regs );

    fc = regs->GR_L( 0 ) & 0x7F;
    mm = (regs->GR_L( 0 ) & SORTL_MM) != 0;

    /* The checks are in the order of their architected priority     */
    if (0
        || fc > SORTL_FC_SVLR
        || !r1 || (r1 & 1)
        || !r2 || (r2 & 1)
        || (GR_A( 1, regs ) & 7)
        || (fc != SORTL_FC_QAF &&        (GR_A( r1, regs ) & 7))
        || (fc != SORTL_FC_QAF && !mm && (GR_A( r2, regs ) & 7))
    )
        ARCH_DEP( program_interrupt )( regs, PGM_SPECIFICATION_EXCEPTION );

    PER_ZEROADDR_CHECK( regs, 1 );

    if (fc == SORTL_FC_QAF)
    {
        ARCH_DEP( sortl_qaf )( regs );
        return;
    }

    regs->psw.cc = 3;
}

#endif /* defined( FEATURE_150_ENH_SORT_FACILITY ) */

#if !defined( _GEN_ARCH )

  #if defined(              _ARCH_NUM_1 )
    #define   _GEN_ARCH     _ARCH_NUM_1
    #include "sortl.c"
  #endif

  #if defined(              _ARCH_NUM_2 )
    #undef    _GEN_ARCH
    #define   _GEN_ARCH     _ARCH_NUM_2
    #include "sortl.c"
  #endif

#endif /*!defined(_GEN_ARCH)*/
