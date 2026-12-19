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
#define DFLTCC_GDHT_SIZE    384         /* GDHT parameter block      */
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
#define PB_HTT( _pb )       ((_pb)[16] & 0x08)
#define PB_BCF( _pb )       ((_pb)[16] & 0x04)
#define PB_BCC( _pb )       ((_pb)[16] & 0x02)
#define PB_BHF( _pb )       ((_pb)[16] & 0x01)
#define PB_DHTGC( _pb )     ((_pb)[17] & 0x20)
#define PB_SBB( _pb )       ((_pb)[18] & 0x07)
#define PB_OESC( _pb )      ((_pb)[19])
#define PB_HL( _pb )        fetch_hw( (_pb) + 44 )
#define PB_HO( _pb )       (fetch_hw( (_pb) + 46 ) & 0x7FFF)

#define PB_CDHTL( _pb )    (fetch_hw( (_pb) + 56 ) & 0x0FFF)

#define SET_PB_FIELD( _pb, _i, _mask, _v )                            \
    ((_pb)[ _i ] = (BYTE)(((_pb)[ _i ] & ~(_mask)) | (_v)))

#define SET_PB_CF( _pb, _v )    SET_PB_FIELD( _pb,  7, 0x01, _v )
#define SET_PB_SBB( _pb, _v )   SET_PB_FIELD( _pb, 18, 0x07, _v )
#define SET_PB_IFS( _pb, _v )   SET_PB_FIELD( _pb, 21, 0x0F, _v )
#define SET_PB_IFL( _pb, _v )   store_hw( (_pb) + 22, _v )
#define SET_PB_HL( _pb, _v )    store_hw( (_pb) + 44, _v )
#define SET_PB_HO( _pb, _v )                                          \
    store_hw( (_pb) + 46, (U16)((fetch_hw( (_pb) + 46 ) & 0x8000) | (_v)) )

#define SET_PB_CDHTL( _pb, _v )                                       \
    store_hw( (_pb) + 56, (U16)((fetch_hw( (_pb) + 56 ) & 0xF000) | (_v)) )

#define PB_CV               48          /* Check value               */
#define PB_EOBS             52          /* EOB symbol, EOB length    */
#define PB_CDHT             64          /* Compressed table          */

#include "dfltcc_codec.h"

/* Worst case of CMPR: strings of 3 bytes in 48 bits, plus the block */
/* header with the compressed table or the pending bytes, plus EOB   */
#define DFLTCC_OUT_SIZE     (2 * DFLTCC_CHUNK + 1024)

/*-------------------------------------------------------------------*/
/* Work areas, one for each host CPU thread. They are allocated once */
/* and kept, because an access exception does not return to us.      */
/*-------------------------------------------------------------------*/
typedef struct DFLTCC_WORK
{
    BYTE         pb [ DFLTCC_PB_SIZE ];             /* Copy of the parameter block */
    BYTE         in [ DFLTCC_PEND + DFLTCC_CHUNK ]; /* Pending and new input       */
    BYTE         win[ DFLTCC_HIST + DFLTCC_CHUNK ]; /* History, uncompressed data  */
    BYTE         out[ DFLTCC_OUT_SIZE ];            /* Compressed data             */
    DFLTCC_DHT   dht;
    DFLTCC_LZ    lz;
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
/* Continuation-state buffer (the contents are model dependent)      */
/*-------------------------------------------------------------------*/
#define CSB_PHASE           0           /* DFLTCC_BOUNDARY, ...      */
#define CSB_FLAGS           1
#define CSB_BFINAL          0x80        /* Last block of the set     */
#define CSB_EOB             0x40        /* CMPR: EOB already stored  */
#define CSB_STORED          2           /* Bytes left, stored block  */
#define CSB_MLEN            4           /* Bytes left, string copy   */
#define CSB_MDIST           6           /* Distance of that string   */
#define CSB_NPEND           8           /* Number of pending bytes   */
#define CSB_SUB             10          /* XPND: bits already used,  */
                                        /* CMPR: bits in the last one*/
#define CSB_PEND            16          /* Pending bytes             */

/* Save the state of XPND, where the pending bytes are input which   */
/* the program considers processed but is not decoded yet            */
static void dfltcc_csb_save( BYTE* csb, const DFLTCC_XPND* x, const BYTE* pend, U32 npend, int sub )
{
    memset( csb, 0, CSB_PEND + DFLTCC_PEND );
    csb[ CSB_PHASE ] = x->phase;
    csb[ CSB_FLAGS ] = x->bfinal ? CSB_BFINAL : 0;
    csb[ CSB_SUB   ] = (BYTE) sub;
    store_hw( csb + CSB_STORED, x->stored );
    store_hw( csb + CSB_MLEN,   x->mlen   );
    store_hw( csb + CSB_MDIST,  x->mdist  );
    store_hw( csb + CSB_NPEND,  (U16) npend );
    memcpy( csb + CSB_PEND, pend, npend );
}

/* Restore the state of XPND, with the pending bytes in w->in, and   */
/* return their number, or -1 if the program has modified the state. */
static int dfltcc_csb_load( DFLTCC_WORK* w )
{
    DFLTCC_XPND*  x     = &w->x;
    const BYTE*   csb   = w->pb + DFLTCC_CSB;
    U32           npend = fetch_hw( csb + CSB_NPEND );
    U32           used;

    x->phase  = csb[ CSB_PHASE ];
    x->bfinal = csb[ CSB_FLAGS ] & CSB_BFINAL ? 1 : 0;
    x->stored = fetch_hw( csb + CSB_STORED );
    x->mlen   = fetch_hw( csb + CSB_MLEN   );
    x->mdist  = fetch_hw( csb + CSB_MDIST  );

    if (0
        || x->phase > DFLTCC_DYNAMIC
        || x->mlen  > 258
        || (x->mlen && (!x->mdist || x->mdist > x->hist))
        || npend > DFLTCC_PEND
        || csb[ CSB_SUB ] > 7
    )
        return -1;

    if (npend)
    {
        memcpy( w->in, csb + CSB_PEND, npend );
        x->bitpos = csb[ CSB_SUB ];
        x->bitend = (U64) npend * 8;
    }

    if (x->phase == DFLTCC_FIXED)
        dfltcc_dht_fixed( x->dht );
    else if (x->phase == DFLTCC_DYNAMIC)
    {
        x->cdhtl = PB_CDHTL( w->pb );
        memcpy( x->cdht, w->pb + PB_CDHT, DFLTCC_PEND );
        if (0
            || x->cdhtl > DFLTCC_PEND * 8
            || dfltcc_dht_parse( x->cdht, 0, x->cdhtl, x->dht, &used )
            || used != x->cdhtl
        )
            return -1;
    }
    return (int) npend;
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
/* DFLTCC-GDHT: Generate Dynamic-Huffman Table                       */
/*-------------------------------------------------------------------*/
static void ARCH_DEP( dfltcc_gdht )( DFLTCC_WORK* w, int r2, REGS* regs )
{
    BYTE*  pb  = w->pb;
    U64    len = GR_A( r2 + 1, regs );

    if (len > DFLTCC_HIST)              /* The rest is not accessed  */
        len = DFLTCC_HIST;
    ARCH_DEP( dfltcc_fetch )( w->win, GR_A( r2, regs ), (U32) len, r2, regs );

    len = dfltcc_gdht( &w->lz, w->win, (U32) len, PB_DHTGC( pb ) ? 1 : 0, pb + PB_CDHT );
    SET_PB_CDHTL( pb, (U16) len );
    PB_MVN ( pb ) = DFLTCC_MODEL;
    PB_OESC( pb ) = 0;

    ARCH_DEP( dfltcc_store )( pb, GR_A( 1, regs ), DFLTCC_GDHT_SIZE, 1, regs );
    regs->psw.cc = 0;
}

/*-------------------------------------------------------------------*/
/* DFLTCC-CMPR: Compress                                             */
/*-------------------------------------------------------------------*/
static void ARCH_DEP( dfltcc_cmpr )( DFLTCC_WORK* w, int r1, int r2, int r3, REGS* regs )
{
    BYTE*        pb    = w->pb;
    BYTE*        csb   = pb + DFLTCC_CSB;
    VADR         addr1 = GR_A( r1, regs ), addr2 = GR_A( r2, regs );
    U64          len1  = GR_A( r1 + 1, regs ), len2 = GR_A( r2 + 1, regs );
    U32          src   = (U32)(len2 < DFLTCC_CHUNK ? len2 : DFLTCC_CHUNK);
    U32          hist, i, n, npend, used, cdhtl = PB_CDHTL( pb );
    U64          start;
    bool         eob   = false, done = false;
    int          rc, cc, len;
    U16          eobs;
    DFLTCC_CMPR  c;
    const DFLTCC_HUFF*  ll = &w->dht.ll;

    if (!PB_HTT( pb ))
        dfltcc_dht_fixed( &w->dht );
    else
    {
        if (cdhtl < 42 || cdhtl > 2283)
            rc = 0x21;
        else if ((rc = dfltcc_dht_parse( pb + PB_CDHT, 0, cdhtl, &w->dht, &used )) < 0
              || (!rc && used != cdhtl))
            rc = 0x2F;
        if (rc)
        {
            ARCH_DEP( dfltcc_invalid )( pb, rc, regs );
            return;
        }
    }

    memset( &c, 0, sizeof( c ));
    c.win    = w->win;
    c.out    = w->out;
    c.dht    = &w->dht;
    c.lz     = &w->lz;
    c.cap    = (len1 < DFLTCC_OUT_SIZE ? len1 : DFLTCC_OUT_SIZE) * 8;
    c.bitpos = start = PB_NT( pb ) ? 0 : PB_SBB( pb );
    c.pos    = hist  = ARCH_DEP( dfltcc_load_history )( w->win, pb, r2, r3, regs );
    c.end    = hist + src;
    ARCH_DEP( dfltcc_fetch )( w->win + hist, addr2, src, r2, regs );
    if (start)                          /* Bits of the previous block   */
        ARCH_DEP( dfltcc_fetch )( w->out, addr1, 1, r1, regs );

    if (PB_CF( pb ))
    {
        /* Resume: first the bits which did not fit. Never a header,    */
        /* not even with BCF = 0                                        */
        npend = fetch_hw( csb + CSB_NPEND );
        n     = csb[ CSB_SUB ];
        eob   = csb[ CSB_FLAGS ] & CSB_EOB;
        if (npend > DFLTCC_PEND || n > 7)
        {
            ARCH_DEP( dfltcc_invalid )( pb, 0xFF, regs );
            return;
        }
        for (i=0; i < npend; i++)
        {
            len = i == npend - 1 && n ? (int) n : 8;
            dfltcc_put( c.out, &c.bitpos, csb[ CSB_PEND + i ] & ((1 << len) - 1), len );
        }
    }
    else if (PB_NT( pb ) || !PB_BCF( pb ))
    {
        dfltcc_put( c.out, &c.bitpos, PB_BHF( pb ) ? 1 : 0, 1 );
        dfltcc_put( c.out, &c.bitpos, PB_HTT( pb ) ? 2 : 1, 2 );
        if (PB_HTT( pb ))
            for (i=0; i < cdhtl; i += n)
            {
                n = cdhtl - i < 8 ? cdhtl - i : 8;
                dfltcc_put( c.out, &c.bitpos, pb[ PB_CDHT + i/8 ] & ((1 << n) - 1), (int) n );
            }
    }

    rc   = dfltcc_compress( &c );
    used = c.pos - hist;

    if (rc == DC_ERROR && !used && c.bitpos == start)
    {
        ARCH_DEP( dfltcc_invalid )( pb, c.oesc, regs );
        return;
    }

    if (rc == DC_DONE && used == len2)
    {
        if (PB_BCC( pb ) && !eob && c.bitpos < c.cap)
        {
            dfltcc_put( c.out, &c.bitpos, ll->code[ DFLTCC_EOB ], ll->len[ DFLTCC_EOB ] );
            eob = true;
        }
        done = (eob || !PB_BCC( pb )) && c.bitpos <= c.cap;
    }

    cc = rc == DC_ERROR ? 2 : done ? 0 : c.bitpos >= c.cap ? 1 : 3;

    if (cc)
    {
        memset( csb, 0, CSB_PEND + DFLTCC_PEND );
        csb[ CSB_FLAGS ] = eob ? CSB_EOB : 0;
        if (c.bitpos > c.cap)
        {
            npend = (U32)((c.bitpos - c.cap + 7) / 8);
            csb[ CSB_SUB ] = (BYTE)(c.bitpos & 7);
            store_hw( csb + CSB_NPEND, (U16) npend );
            memcpy( csb + CSB_PEND, c.out + c.cap / 8, npend );
        }
    }
    if (c.bitpos > c.cap)
        c.bitpos = c.cap;
    n = (U32)((c.bitpos + 7) / 8);      /* Including the last, partial byte */

    /* From here on there must not be any access exception */
    ARCH_DEP( dfltcc_check_store  )( addr1, n, r1, regs );
    ARCH_DEP( dfltcc_save_history )( false, w->win + hist, used, pb, r3, regs );

    ARCH_DEP( dfltcc_store )( c.out, addr1, n, r1, regs );
    dfltcc_update_check( pb, w->win + hist, used );
    ARCH_DEP( dfltcc_save_history )( true,  w->win + hist, used, pb, r3, regs );

    PB_MVN ( pb ) = DFLTCC_MODEL;
    PB_OESC( pb ) = (BYTE) c.oesc;
    SET_PB_CF ( pb, cc ? 1 : 0 );
    pb[16] &= 0x7F;                                 /* NT = 0        */
    SET_PB_SBB( pb, (int)(c.bitpos & 7) );

    /* The EOB symbol, with its first bit leftmost */
    len = ll->len[ DFLTCC_EOB ];
    for (eobs=0, i=0; i < (U32) len; i++)
        eobs |= (U16)((ll->code[ DFLTCC_EOB ] >> i & 1) << (15 - i));
    store_hw( pb + PB_EOBS, (U16)((fetch_hw( pb + PB_EOBS ) & 1) | eobs) );
    SET_PB_FIELD( pb, PB_EOBS + 2, 0xF0, len << 4 );

    ARCH_DEP( dfltcc_store )( pb, GR_A( 1, regs ), DFLTCC_PB_SIZE, 1, regs );

    n = (U32)(c.bitpos / 8);
    SET_GR_A( r1,     regs, (addr1 + n   ) & ADDRESS_MAXWRAP( regs ));
    SET_GR_A( r1 + 1, regs, len1 - n );
    SET_GR_A( r2,     regs, (addr2 + used) & ADDRESS_MAXWRAP( regs ));
    SET_GR_A( r2 + 1, regs, len2 - used );
    regs->psw.cc = cc;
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
    U64           start;
    U32           hist, n, got = 0, out, used, npend = 0;
    int           rc, cc, sbb;

    memset( x, 0, sizeof( *x ));
    x->in     = w->in;
    x->bitpos = PB_NT( pb ) ? 0 : PB_SBB( pb );
    x->win    = w->win;
    x->dht    = &w->dht;
    x->hist   = x->outpos = hist =
        ARCH_DEP( dfltcc_load_history )( w->win, pb, r1, r3, regs );
    x->outend = hist + (U32)(len1 < DFLTCC_CHUNK ? len1 : DFLTCC_CHUNK);

    if (PB_CF( pb ))
    {
        if ((rc = dfltcc_csb_load( w )) < 0)
        {
            ARCH_DEP( dfltcc_invalid )( pb, 0xFF, regs );
            return;
        }
        npend = rc;
    }
    start = x->bitpos;
    if (!npend)                         /* No input yet, not even the   */
        x->bitend = start;              /* rest of the byte at SBB      */

    /* Fetch by page and only when needed, so that storage after the */
    /* end of the compressed-data set is not accessed                */
    do
    {
        if (got < max2)
        {
            n = PAGEFRAME_PAGESIZE - ((addr2 + got) & PAGEFRAME_BYTEMASK);
            if (n > max2 - got)
                n = max2 - got;
            ARCH_DEP( dfltcc_fetch )( w->in + npend + got, addr2 + got, n, r2, regs );
            got += n;
            x->bitend = (U64)(npend + got) * 8;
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

    out = x->outpos - hist;

    if (rc == DX_ERROR && !out && x->bitpos == start)
    {
        ARCH_DEP( dfltcc_invalid )( pb, x->oesc, regs );
        return;
    }

    n   = (U32)(x->bitpos / 8);
    sbb = (int)(x->bitpos % 8);

    if (cc == 2 && rc == DX_NEEDIN)
    {                                   /* Keep the incomplete element, */
        used   = got;                   /* as clients need R2+1 = 0     */
        npend += got - n;
    }
    else if (n < npend)                 /* Still in the pending bytes   */
    {
        used   = 0;
        npend -= n;
    }
    else
    {
        used   = n - npend;
        npend  = 0;
    }

    if (cc)
        dfltcc_csb_save( pb + DFLTCC_CSB, x, w->in + n, npend, npend ? sbb : 0 );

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
    SET_PB_SBB( pb, npend ? 0 : sbb );
    SET_PB_IFS( pb, !cc ? 0 : x->phase == DFLTCC_BOUNDARY ? 0x0E
                             : 0x06 + 2 * x->phase + x->bfinal );
    SET_PB_IFL( pb, x->stored );
    if (cc && x->phase == DFLTCC_DYNAMIC)
    {
        SET_PB_CDHTL( pb, x->cdhtl );
        memcpy( pb + PB_CDHT, x->cdht, DFLTCC_PEND );
    }
    else
    {
        SET_PB_CDHTL( pb, 0 );
        memset( pb + PB_CDHT, 0, DFLTCC_PEND );
    }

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

    pb[0]  = 0x80 >> DFLTCC_FC_QAF | 0x80 >> DFLTCC_FC_GDHT | 0x80 >> DFLTCC_FC_CMPR | 0x80 >> DFLTCC_FC_XPND;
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
    U32  size;                          /* Parameter block size      */
    DFLTCC_WORK*  w;                    /* Work area                 */

    RRF_RM( inst, regs, r1, r2, r3, m4 );
    UNREFERENCED( m4 );

    TXFC_INSTR_CHECK( regs );

    fc   = regs->GR_L( 0 ) & 0x7F;
    circ = (fc == DFLTCC_FC_CMPR || fc == DFLTCC_FC_XPND) && (regs->GR_L( 0 ) & DFLTCC_HBT_CIRC);

    /* The checks are in the order of their architected priority     */
    if (0
        || (fc != DFLTCC_FC_QAF  && fc != DFLTCC_FC_GDHT &&
            fc != DFLTCC_FC_CMPR && fc != DFLTCC_FC_XPND)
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

    size = fc == DFLTCC_FC_GDHT ? DFLTCC_GDHT_SIZE : DFLTCC_PB_SIZE;
    ARCH_DEP( dfltcc_fetch       )( w->pb, GR_A( 1, regs ), size, 1, regs );
    ARCH_DEP( dfltcc_check_store )(        GR_A( 1, regs ), size, 1, regs );

    if (PB_FORMAT( w->pb ))
    {
        ARCH_DEP( dfltcc_invalid )( w->pb, 0x01, regs );
        return;
    }

    if (!GR_A( r2 + 1, regs ) && (fc == DFLTCC_FC_GDHT || !PB_CF( w->pb )))
        ARCH_DEP( program_interrupt )( regs, PGM_SPECIFICATION_EXCEPTION );

    if (fc == DFLTCC_FC_GDHT)
    {
        PER_ZEROADDR_LCHECK( regs, r2, r2 + 1 );
        ARCH_DEP( dfltcc_gdht )( w, r2, regs );
        return;
    }

    if (fc == DFLTCC_FC_CMPR && !GR_A( r1 + 1, regs ))
    {
        regs->psw.cc = 1;
        return;
    }

    if (!PB_NT( w->pb ) && PB_HL( w->pb ) > DFLTCC_HIST)
    {
        ARCH_DEP( dfltcc_invalid )( w->pb, 0x02, regs );
        return;
    }

    PER_ZEROADDR_LCHECK2( regs, r1, r1 + 1, r2, r2 + 1 );
    if (circ)
        PER_ZEROADDR_CHECK( regs, r3 );

    if (fc == DFLTCC_FC_CMPR)
        ARCH_DEP( dfltcc_cmpr )( w, r1, r2, circ ? r3 : 0, regs );
    else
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
