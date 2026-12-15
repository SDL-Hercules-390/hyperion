/* DFLTCC.C     (C) and others 2026                                  */
/*              z/Architecture DEFLATE CONVERSION CALL               */
/*                                                                   */
/*   Released under "The Q Public License Version 1"                 */
/*   (http://www.hercules-390.org/herclic.html) as modifications to  */
/*   Hercules.                                                       */

/*-------------------------------------------------------------------*/
/* B939 DFLTCC, DEFLATE-conversion facility (bit 151).               */
/* Reference: z/Architecture Principles of Operation, SA22-7832-13,  */
/* pages 26-17 to 26-61.                                             */
/*                                                                   */
/* Nothing is stored into guest storage or registers until all the   */
/* operands have been fetched and checked, so that an access         */
/* exception always leaves the instruction ready to be reexecuted.   */
/*-------------------------------------------------------------------*/

#include "hstdinc.h"

#define _DFLTCC_C_
#define _HENGINE_DLL_

#include "hercules.h"
#include "opcode.h"
#include "inline.h"

#if defined( FEATURE_151_DEFLATE_CONV_FACILITY )

#if !defined( DFLTCC_ARCH_INDEPENDENT )
#define DFLTCC_ARCH_INDEPENDENT

#define DFLTCC_QAF          0           /* Query available functions */
#define DFLTCC_GDHT         1           /* Generate dynamic table    */
#define DFLTCC_CMPR         2           /* Compress                  */
#define DFLTCC_XPND         4           /* Expand                    */

#define DFLTCC_QAF_SIZE     32          /* Query parameter block     */

#endif /* !defined( DFLTCC_ARCH_INDEPENDENT ) */

/*-------------------------------------------------------------------*/
/* DFLTCC-QAF: Query Available Functions                             */
/*-------------------------------------------------------------------*/
static void ARCH_DEP( dfltcc_qaf )( REGS* regs )
{
    BYTE pb[ DFLTCC_QAF_SIZE ] = {0};

    pb[0]  = 0x80 >> DFLTCC_QAF;
    pb[24] = 0x80;                      /* Parameter block format 0  */

    ARCH_DEP( vstorec )( pb, sizeof( pb ) - 1,
        GR_A( 1, regs ) & ADDRESS_MAXWRAP( regs ), 1, regs );
    regs->psw.cc = 0;
}

/*-------------------------------------------------------------------*/
/* B939 DFLTCC - Deflate Conversion Call                     [RRF-a] */
/*-------------------------------------------------------------------*/
DEF_INST( deflate_conversion_call )
{
    int  r1, r2, r3, m4;                /* Values of R and M fields  */
    int  fc;                            /* Function code             */

    RRF_RM( inst, regs, r1, r2, r3, m4 );
    UNREFERENCED( m4 );

    TXFC_INSTR_CHECK( regs );

    fc = regs->GR_L( 0 ) & 0x7F;

    if (0
        || fc != DFLTCC_QAF
        || !r1 || (r1 & 1)
        || !r2 || (r2 & 1)
        || r3 < 2
        || (GR_A( 1, regs ) & 7)
    )
        ARCH_DEP( program_interrupt )( regs, PGM_SPECIFICATION_EXCEPTION );

    PER_ZEROADDR_CHECK( regs, 1 );

    ARCH_DEP( dfltcc_qaf )( regs );
}

#endif /* defined( FEATURE_151_DEFLATE_CONV_FACILITY ) */

#if !defined( _GEN_ARCH )

  #if defined(              _ARCH_NUM_1 )
    #define   _GEN_ARCH     _ARCH_NUM_1
    #include "dfltcc.c"
  #endif

  #if defined(              _ARCH_NUM_2 )
    #undef    _GEN_ARCH
    #define   _GEN_ARCH     _ARCH_NUM_2
    #include "dfltcc.c"
  #endif

#endif /*!defined(_GEN_ARCH)*/
