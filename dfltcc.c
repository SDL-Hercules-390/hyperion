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

#define DFLTCC_FC_QAF       0           /* Query available functions */
#define DFLTCC_FC_GDHT      1           /* Generate dynamic table    */
#define DFLTCC_FC_CMPR      2           /* Compress                  */
#define DFLTCC_FC_XPND      4           /* Expand                    */

#define DFLTCC_HBT_CIRC     0x80        /* Circular history buffer   */

#define DFLTCC_QAF_SIZE     32          /* Query parameter block     */
#define DFLTCC_PB_SIZE      1536        /* CMPR/XPND parameter block */
#define DFLTCC_CSB          384         /* Continuation-state buffer */

#define DFLTCC_MODEL        1           /* Our model-version number  */

/*-------------------------------------------------------------------*/
/* Parameter block format 0                                          */
/*-------------------------------------------------------------------*/
#define PB_FORMAT( _pb )    ((_pb)[ 1] & 0x0F)
#define PB_MVN( _pb )       ((_pb)[ 2])
#define PB_CF( _pb )        ((_pb)[ 7] & 0x01)
#define PB_NT( _pb )        ((_pb)[16] & 0x80)
#define PB_CVT( _pb )       ((_pb)[16] & 0x20)
#define PB_SBB( _pb )       ((_pb)[18] & 0x07)
#define PB_OESC( _pb )      ((_pb)[19])
#define PB_HL( _pb )        fetch_hw( (_pb) + 44 )
#define PB_HO( _pb )       (fetch_hw( (_pb) + 46 ) & 0x7FFF)

#define SET_PB_FIELD( _pb, _i, _mask, _v )                            \
    ((_pb)[ _i ] = (BYTE)(((_pb)[ _i ] & ~(_mask)) | (_v)))

#define SET_PB_CF( _pb, _v )    SET_PB_FIELD( _pb,  7, 0x01, _v )
#define SET_PB_SBB( _pb, _v )   SET_PB_FIELD( _pb, 18, 0x07, _v )
#define SET_PB_IFS( _pb, _v )   SET_PB_FIELD( _pb, 21, 0x0F, _v )
#define SET_PB_IFL( _pb, _v )   store_hw( (_pb) + 22, _v )
#define SET_PB_HL( _pb, _v )    store_hw( (_pb) + 44, _v )
#define SET_PB_HO( _pb, _v )                                          \
    store_hw( (_pb) + 46, (U16)((fetch_hw( (_pb) + 46 ) & 0x8000) | (_v)) )

#define PB_CV               48          /* Check value               */
#define PB_CDHTL            56          /* Compressed table length   */
#define PB_CDHT             64          /* Compressed table          */

#include "dfltcc_codec.h"

/*-------------------------------------------------------------------*/
/* Work areas, one for each host CPU thread. They are allocated once */
/* and kept, because an access exception does not return to us.      */
/*-------------------------------------------------------------------*/
typedef struct DFLTCC_WORK
{
    BYTE         pb [ DFLTCC_PB_SIZE ];             /* Copy of the parameter block */
    BYTE         in [ DFLTCC_PEND + DFLTCC_CHUNK ]; /* Pending and new input       */
    BYTE         win[ DFLTCC_HIST + DFLTCC_CHUNK ]; /* History, uncompressed data  */
    DFLTCC_DHT   dht;
    DFLTCC_XPND  x;
}
DFLTCC_WORK;

static DFLTCC_WORK*  dfltcc_work[ MAX_CPU_ENGS ];

static DFLTCC_WORK* dfltcc_get_work( REGS* regs )
{
    /* (the CPU address of a SIE guest is not unique) */
    int  cpu = HOSTREGS->cpuad;

    if (!dfltcc_work[ cpu ])
         dfltcc_work[ cpu ] = malloc( sizeof( DFLTCC_WORK ));
    return dfltcc_work[ cpu ];
}

/*-------------------------------------------------------------------*/
/* Update the check value with "len" bytes of uncompressed data      */
/*-------------------------------------------------------------------*/
static void dfltcc_update_check( BYTE* pb, const BYTE* data, U32 len )
{
    BYTE*  cv = pb + PB_CV;

    if (PB_CVT( pb ))
        store_fw( cv, dfltcc_adler32( PB_NT( pb ) ? 1 : fetch_fw( cv ), data, len ));
    else                                /* (little-endian)           */
        store_fw( cv, bswap_32( dfltcc_crc32( PB_NT( pb ) ? 0 : bswap_32( fetch_fw( cv )), data, len )));
}

#endif /* !defined( DFLTCC_ARCH_INDEPENDENT ) */

/*-------------------------------------------------------------------*/
/* Fetch, check and store operands of any length                     */
/*-------------------------------------------------------------------*/
static void ARCH_DEP( dfltcc_fetch )( BYTE* dst, VADR addr, U32 len, int arn, REGS* regs )
{
    U32  n;

    for (; len; len -= n, dst += n, addr += n)
    {
        n = len < 256 ? len : 256;
        ARCH_DEP( vfetchc )( dst, n - 1, addr & ADDRESS_MAXWRAP( regs ), arn, regs );
    }
}

static void ARCH_DEP( dfltcc_check_store )( VADR addr, U32 len, int arn, REGS* regs )
{
    U32  n;

    for (; len; len -= n, addr += n)
    {
        n = PAGEFRAME_PAGESIZE - (addr & PAGEFRAME_BYTEMASK);
        if (n > len)
            n = len;
        ARCH_DEP( validate_operand )( addr & ADDRESS_MAXWRAP( regs ), arn, n - 1, ACCTYPE_WRITE_SKP, regs );
    }
}

static void ARCH_DEP( dfltcc_store )( const BYTE* src, VADR addr, U32 len, int arn, REGS* regs )
{
    U32  n;

    for (; len; len -= n, src += n, addr += n)
    {
        n = len < 256 ? len : 256;
        ARCH_DEP( vstorec )( src, n - 1, addr & ADDRESS_MAXWRAP( regs ), arn, regs );
    }
}

/*-------------------------------------------------------------------*/
/* Fetch the history into "dst" and return its length. The in-line   */
/* history (r3 == 0) ends at the operand designated by "r".          */
/*-------------------------------------------------------------------*/
static U32 ARCH_DEP( dfltcc_load_history )( BYTE* dst, const BYTE* pb, int r, int r3, REGS* regs )
{
    U32  hl = PB_NT( pb ) ? 0 : PB_HL( pb );
    U32  ho = PB_HO( pb );
    U32  n;

    if (!r3)
        ARCH_DEP( dfltcc_fetch )( dst, GR_A( r, regs ) - hl, hl, r, regs );
    else
    {
        n = DFLTCC_HIST - ho;
        if (n > hl)
            n = hl;
        ARCH_DEP( dfltcc_fetch )( dst,     GR_A( r3, regs ) + ho, n,      r3, regs );
        ARCH_DEP( dfltcc_fetch )( dst + n, GR_A( r3, regs ),      hl - n, r3, regs );
    }
    return hl;
}

/*-------------------------------------------------------------------*/
/* Add "len" bytes to the history. Called twice: first to check the  */
/* access to the circular buffer, then to store and to update HL, HO */
/*-------------------------------------------------------------------*/
static void ARCH_DEP( dfltcc_save_history )( bool store, const BYTE* data, U32 len, BYTE* pb, int r3, REGS* regs )
{
    U32  hl  = PB_NT( pb ) ? 0 : PB_HL( pb );
    U32  ho  = PB_HO( pb );
    U32  n   = len < DFLTCC_HIST ? len : DFLTCC_HIST;
    U32  pos = (ho + hl + len - n) % DFLTCC_HIST;
    U32  n1  = DFLTCC_HIST - pos;

    if (n1 > n)
        n1 = n;
    data += len - n;

    if (!store)
    {
        if (r3)
        {
            ARCH_DEP( dfltcc_check_store )( GR_A( r3, regs ) + pos, n1,     r3, regs );
            ARCH_DEP( dfltcc_check_store )( GR_A( r3, regs ),       n - n1, r3, regs );
        }
        return;
    }

    if (r3)
    {
        ARCH_DEP( dfltcc_store )( data,      GR_A( r3, regs ) + pos, n1,     r3, regs );
        ARCH_DEP( dfltcc_store )( data + n1, GR_A( r3, regs ),       n - n1, r3, regs );
        if (hl + len > DFLTCC_HIST)
            SET_PB_HO( pb, (ho + hl + len) % DFLTCC_HIST );
    }
    hl += len;
    SET_PB_HL( pb, (U16)(hl < DFLTCC_HIST ? hl : DFLTCC_HIST) );
}

/*-------------------------------------------------------------------*/
/* End with an invalid-input condition found before any processing   */
/*-------------------------------------------------------------------*/
static void ARCH_DEP( dfltcc_invalid )( BYTE* pb, int oesc, REGS* regs )
{
    PB_MVN ( pb ) = DFLTCC_MODEL;
    PB_OESC( pb ) = (BYTE) oesc;
    ARCH_DEP( dfltcc_store )( pb, GR_A( 1, regs ), 24, 1, regs );
    regs->psw.cc = 2;
}

/*-------------------------------------------------------------------*/
/* DFLTCC-XPND: Expand                                               */
/*-------------------------------------------------------------------*/
static void ARCH_DEP( dfltcc_xpnd )( DFLTCC_WORK* w, int r1, int r2, int r3, REGS* regs )
{
    BYTE*         pb   = w->pb;
    DFLTCC_XPND*  x    = &w->x;
    VADR          addr1 = GR_A( r1, regs ), addr2 = GR_A( r2, regs );
    U64           len1  = GR_A( r1 + 1, regs ), len2 = GR_A( r2 + 1, regs );
    U32           max2  = (U32)(len2 < DFLTCC_CHUNK ? len2 : DFLTCC_CHUNK);
    U32           hist, n, got = 0, out, used;
    int           rc, cc, sbb;

    memset( x, 0, sizeof( *x ));
    x->in     = w->in;
    x->bitpos = PB_NT( pb ) ? 0 : PB_SBB( pb );
    x->win    = w->win;
    x->dht    = &w->dht;
    x->hist   = x->outpos = hist =
        ARCH_DEP( dfltcc_load_history )( w->win, pb, r1, r3, regs );
    x->outend = hist + (U32)(len1 < DFLTCC_CHUNK ? len1 : DFLTCC_CHUNK);

    /* Fetch by page and only when needed, so that storage after the */
    /* end of the compressed-data set is not accessed                */
    do
    {
        if (got < max2)
        {
            n = PAGEFRAME_PAGESIZE - ((addr2 + got) & PAGEFRAME_BYTEMASK);
            if (n > max2 - got)
                n = max2 - got;
            ARCH_DEP( dfltcc_fetch )( w->in + got, addr2 + got, n, r2, regs );
            got += n;
            x->bitend += (U64) n * 8;
        }
        rc = dfltcc_expand( x );
    }
    while (rc == DX_NEEDIN && got < max2);

    switch (rc)
    {
    case DX_DONE:    cc = 0;                       break;
    case DX_NEEDOUT: cc = x->outend - hist == len1 ? 1 : 3;  break;
    case DX_NEEDIN:  cc = got == len2 ? 2 : 3;     break;
    default:         cc = 2;                       break;
    }

    out  = x->outpos - hist;
    used = (U32)(x->bitpos / 8);
    sbb  = (int)(x->bitpos % 8);

    if (rc == DX_ERROR && !out && x->bitpos == (PB_NT( pb ) ? 0U : PB_SBB( pb )))
    {
        ARCH_DEP( dfltcc_invalid )( pb, x->oesc, regs );
        return;
    }

    /* From here on there must not be any access exception */
    ARCH_DEP( dfltcc_check_store  )( addr1, out, r1, regs );
    ARCH_DEP( dfltcc_save_history )( false, x->win + hist, out, pb, r3, regs );

    ARCH_DEP( dfltcc_store )( x->win + hist, addr1, out, r1, regs );
    dfltcc_update_check( pb, x->win + hist, out );
    ARCH_DEP( dfltcc_save_history )( true,  x->win + hist, out, pb, r3, regs );

    PB_MVN ( pb ) = DFLTCC_MODEL;
    PB_OESC( pb ) = (BYTE) x->oesc;
    SET_PB_CF ( pb, cc ? 1 : 0 );
    pb[16] &= 0x7F;                                 /* NT = 0        */
    SET_PB_SBB( pb, sbb );
    SET_PB_IFS( pb, !cc ? 0 : x->phase == DFLTCC_BOUNDARY ? 0x0E
                             : 0x06 + 2 * x->phase + x->bfinal );
    SET_PB_IFL( pb, x->stored );
    memset( pb + PB_CDHTL, 0, 2 );
    memset( pb + PB_CDHT,  0, DFLTCC_PEND );

    ARCH_DEP( dfltcc_store )( pb, GR_A( 1, regs ), DFLTCC_PB_SIZE, 1, regs );

    SET_GR_A( r1,     regs, (addr1 + out ) & ADDRESS_MAXWRAP( regs ));
    SET_GR_A( r1 + 1, regs, len1 - out );
    SET_GR_A( r2,     regs, (addr2 + used) & ADDRESS_MAXWRAP( regs ));
    SET_GR_A( r2 + 1, regs, len2 - used );
    regs->psw.cc = cc;
}

/*-------------------------------------------------------------------*/
/* DFLTCC-QAF: Query Available Functions                             */
/*-------------------------------------------------------------------*/
static void ARCH_DEP( dfltcc_qaf )( REGS* regs )
{
    BYTE pb[ DFLTCC_QAF_SIZE ] = {0};

    pb[0]  = 0x80 >> DFLTCC_FC_QAF | 0x80 >> DFLTCC_FC_XPND;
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
    bool circ;                          /* Circular history buffer   */
    DFLTCC_WORK*  w;                    /* Work area                 */

    RRF_RM( inst, regs, r1, r2, r3, m4 );
    UNREFERENCED( m4 );

    TXFC_INSTR_CHECK( regs );

    fc   = regs->GR_L( 0 ) & 0x7F;
    circ = fc == DFLTCC_FC_XPND && (regs->GR_L( 0 ) & DFLTCC_HBT_CIRC);

    /* The checks are in the order of their architected priority     */
    if (0
        || (fc != DFLTCC_FC_QAF && fc != DFLTCC_FC_XPND)
        || !r1 || (r1 & 1)
        || !r2 || (r2 & 1)
        || r3 < 2
        || (GR_A( 1, regs ) & 7)
        || (circ && (GR_A( r3, regs ) & 0xFFF))
    )
        ARCH_DEP( program_interrupt )( regs, PGM_SPECIFICATION_EXCEPTION );

    PER_ZEROADDR_CHECK( regs, 1 );

    if (fc == DFLTCC_FC_QAF)
    {
        ARCH_DEP( dfltcc_qaf )( regs );
        return;
    }

    if (!(w = dfltcc_get_work( regs )))
    {
        regs->psw.cc = 3;               /* Nothing processed: retry  */
        return;
    }

    ARCH_DEP( dfltcc_fetch       )( w->pb, GR_A( 1, regs ), DFLTCC_PB_SIZE, 1, regs );
    ARCH_DEP( dfltcc_check_store )(        GR_A( 1, regs ), DFLTCC_PB_SIZE, 1, regs );

    if (PB_FORMAT( w->pb ))
    {
        ARCH_DEP( dfltcc_invalid )( w->pb, 0x01, regs );
        return;
    }

    if (!GR_A( r2 + 1, regs ) && !PB_CF( w->pb ))
        ARCH_DEP( program_interrupt )( regs, PGM_SPECIFICATION_EXCEPTION );

    if (!PB_NT( w->pb ) && PB_HL( w->pb ) > DFLTCC_HIST)
    {
        ARCH_DEP( dfltcc_invalid )( w->pb, 0x02, regs );
        return;
    }

    PER_ZEROADDR_LCHECK2( regs, r1, r1 + 1, r2, r2 + 1 );
    if (circ)
        PER_ZEROADDR_CHECK( regs, r3 );

    ARCH_DEP( dfltcc_xpnd )( w, r1, r2, circ ? r3 : 0, regs );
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
