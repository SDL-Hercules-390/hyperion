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
/*                                                                   */
/* The records are stored in windows of up to 4K bytes. Each window  */
/* is complete in itself: it also updates the registers and the      */
/* parameter block, so that an access exception always leaves the    */
/* instruction ready to be reexecuted, and is never recognized more  */
/* than 4K bytes to the right of the operand addresses.              */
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
#define SORTL_LISTS         128         /* Maximum number of lists   */
#define SORTL_WINDOW        4096        /* Also the maximum record   */
#define SORTL_MAX           65536       /* Bytes for each execution  */
#define SORTL_OLD           16          /* Output-list delineation   */

#define SORTL_MODEL         1           /* Our model-version number  */

/*-------------------------------------------------------------------*/
/* Parameter block format 0                                          */
/*-------------------------------------------------------------------*/
#define PB_PBVN             0           /* Number of lists, format   */
#define PB_MVN              2           /* Model-version number      */
#define PB_FLAGS            7           /* Sort order, continuation  */
#define   PB_SO             0x80
#define   PB_CF             0x01
#define PB_KEY              10          /* Length of the keys        */
#define PB_PAYLOAD          14          /* Length of the payloads    */
#define PB_AILCC            33          /* Number of the last list   */
#define PB_EILCL            40          /* Empty-input-lists control */
#define   PB_EILCL_0        0x80        /*   End if list 0 is empty  */
#define   PB_EILCL_N        0x40        /*   End if another is empty */
#define   PB_EILF           0x20        /* Empty-input-list flag     */
#define PB_EILN             41          /* ... and number            */
#define PB_IILF             46          /* Incomplete-list flag      */
#define   PB_IILF_ON        0x80
#define PB_IILN             47          /* ... and number            */
#define PB_CRRB             56          /* Record-recall buffer      */
#define PB_CSB              64          /* Continuation-state buffer */
#define PB_LISTS            576         /* Input lists               */
#define PB_SIZE( _lists )   (PB_LISTS + 16 * (_lists))

#define PB_LIST_ADDR( _pb, _n )     ((_pb) + PB_LISTS + 16 * (_n))
#define PB_LIST_LEN( _pb, _n )      ((_pb) + PB_LISTS + 16 * (_n) + 8)

/* Continuation-state buffer (the contents are model dependent)      */
#define CSB_FLAGS           (PB_CSB +  0)
#define   CSB_OPEN          0x80        /* An output list is open    */
#define CSB_ADDR            (PB_CSB +  8)  /* Its address            */
#define CSB_LEN             (PB_CSB + 16)  /* Its length until now   */

/*-------------------------------------------------------------------*/
/* Work area                                                         */
/*-------------------------------------------------------------------*/
typedef struct SORTL_WORK
{
    BYTE  pb  [ PB_SIZE( SORTL_LISTS ) ];   /* Copy of the parameter block  */
    BYTE  out [ SORTL_WINDOW ];             /* Records not yet stored       */
    BYTE  old [ SORTL_WINDOW ];             /* Delineations not yet stored  */
    BYTE  prev[ SORTL_WINDOW ];             /* Key of the last record       */
    BYTE  rec [ SORTL_LISTS ][ SORTL_WINDOW ];  /* Current record of each list */

    U32   len [ SORTL_LISTS ];              /* Length of that record        */
    U32   used[ SORTL_LISTS ];              /* Bytes used in this window    */
    U32   run [ SORTL_LISTS ];              /* Output list it belongs to    */
    BYTE  heap[ SORTL_LISTS ];              /* The lists, next record first */
    U32   nheap;
    U32   cur;                              /* Current output list          */

    U32   pbsize;
    U32   nlists;                           /* Active lists                 */
    U32   key;                              /* Length of the keys           */
    U32   nout;                             /* Bytes in out                 */
    U32   nold;                             /* Bytes in old                 */
    U32   fixed;                            /* Key and payload, or key and
                                               payload length if variable   */
    bool  var;                              /* Variable-length records      */
    bool  mm;                               /* Merge mode                   */
    bool  desc;                             /* Descending order             */
    bool  open;                             /* An output list is open       */
    U64   oaddr, olen;                      /* Its address and length       */

    int   r1, r2;
    U64   addr1, len1;                      /* Operand 1, without out       */
    U64   addr2, len2;                      /* Operand 2, without old       */
}
SORTL_WORK;

static SORTL_WORK*  sortl_work[ MAX_CPU_ENGS ];

static SORTL_WORK* sortl_get_work( REGS* regs )
{
    /* (the CPU address of a SIE guest is not unique) */
    int  cpu = HOSTREGS->cpuad;

    if (!sortl_work[ cpu ])
         sortl_work[ cpu ] = malloc( sizeof( SORTL_WORK ));
    return sortl_work[ cpu ];
}

/*-------------------------------------------------------------------*/
/* Compare two keys in the sort order                                */
/*-------------------------------------------------------------------*/
static inline int sortl_compare( const SORTL_WORK* w, const BYTE* a, const BYTE* b )
{
    int  rc = memcmp( a, b, w->key );
    return w->desc ? -rc : rc;
}

/*-------------------------------------------------------------------*/
/* Is the record of list a to be stored before the one of list b?    */
/*-------------------------------------------------------------------*/
static bool sortl_before( const SORTL_WORK* w, int a, int b )
{
    int  rc;

    if (w->run[a] != w->run[b])
        return w->run[a] < w->run[b];
    rc = sortl_compare( w, w->rec[a], w->rec[b] );
    return rc ? rc < 0 : a > b;         /* Equal: highest list first */
}

static void sortl_sift( SORTL_WORK* w, U32 i )
{
    BYTE  n = w->heap[i];
    U32   c;

    while ((c = 2*i + 1) < w->nheap)
    {
        if (c + 1 < w->nheap && sortl_before( w, w->heap[c+1], w->heap[c] ))
            c++;
        if (!sortl_before( w, w->heap[c], n ))
            break;
        w->heap[i] = w->heap[c];
        i = c;
    }
    w->heap[i] = n;
}

/*-------------------------------------------------------------------*/
/* Can the current record of a list be added to the open output list */
/* or only to the next one?                                          */
/*-------------------------------------------------------------------*/
static void sortl_set_run( SORTL_WORK* w, int n )
{
    w->run[n] = w->cur + (w->open && sortl_compare( w, w->rec[n], w->prev ) < 0);
}

/*-------------------------------------------------------------------*/
/* End the open output list                                          */
/*-------------------------------------------------------------------*/
static void sortl_close( SORTL_WORK* w )
{
    store_dw( w->old + w->nold,     w->oaddr );
    store_dw( w->old + w->nold + 8, w->olen  );
    w->nold += SORTL_OLD;
    w->open  = false;
}

#endif /* !defined( SORTL_ARCH_INDEPENDENT ) */

/*-------------------------------------------------------------------*/
/* Fetch, check and store operands of any length                     */
/*-------------------------------------------------------------------*/
static void ARCH_DEP( sortl_fetch )( BYTE* dst, VADR addr, U32 len, int arn, REGS* regs )
{
    U32  n;

    for (; len; len -= n, dst += n, addr += n)
    {
        n = len < 256 ? len : 256;
        ARCH_DEP( vfetchc )( dst, n - 1, addr & ADDRESS_MAXWRAP( regs ), arn, regs );
    }
}

static void ARCH_DEP( sortl_check_store )( VADR addr, U32 len, int arn, REGS* regs )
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

static void ARCH_DEP( sortl_store )( const BYTE* src, VADR addr, U32 len, int arn, REGS* regs )
{
    U32  n;

    for (; len; len -= n, src += n, addr += n)
    {
        n = len < 256 ? len : 256;
        ARCH_DEP( vstorec )( src, n - 1, addr & ADDRESS_MAXWRAP( regs ), arn, regs );
    }
}

/*-------------------------------------------------------------------*/
/* Store the current window and update the registers and the         */
/* parameter block. When "more", the operation can be resumed.       */
/*-------------------------------------------------------------------*/
static void ARCH_DEP( sortl_commit )( SORTL_WORK* w, bool more, REGS* regs )
{
    BYTE*  pb   = w->pb;
    VADR   crrb = fetch_dw( pb + PB_CRRB ) & ~(U64) 0xFFF;
    U32    nkey = more && !w->mm && w->nout ? w->key : 0;
    U32    n;

    ARCH_DEP( sortl_check_store )( w->addr1, w->nout, w->r1, regs );
    ARCH_DEP( sortl_check_store )( w->addr2, w->nold, w->r2, regs );
    ARCH_DEP( sortl_check_store )( crrb,     nkey,    1,     regs );
    ARCH_DEP( sortl_check_store )( GR_A( 1, regs ), w->pbsize, 1, regs );

    /* From here on there must not be any access exception */
    pb[ PB_MVN ] = SORTL_MODEL;
    if (more)
    {
        pb[ PB_FLAGS  ] |= PB_CF;
        pb[ CSB_FLAGS ]  = w->open ? CSB_OPEN : 0;
        store_dw( pb + CSB_ADDR, w->oaddr );
        store_dw( pb + CSB_LEN,  w->olen  );
    }
    else
        pb[ PB_FLAGS ] &= ~PB_CF;

    for (n=0; n < w->nlists; n++)
    {
        store_dw( PB_LIST_ADDR( pb, n ), (fetch_dw( PB_LIST_ADDR( pb, n )) + w->used[n]) & ADDRESS_MAXWRAP( regs ));
        store_dw( PB_LIST_LEN ( pb, n ),  fetch_dw( PB_LIST_LEN ( pb, n )) - w->used[n] );
        w->used[n] = 0;
    }

    ARCH_DEP( sortl_store )( w->out,  w->addr1, w->nout, w->r1, regs );
    ARCH_DEP( sortl_store )( w->old,  w->addr2, w->nold, w->r2, regs );
    ARCH_DEP( sortl_store )( w->prev, crrb,     nkey,    1,     regs );
    ARCH_DEP( sortl_store )( pb, GR_A( 1, regs ), w->pbsize, 1, regs );

    w->addr1 = (w->addr1 + w->nout) & ADDRESS_MAXWRAP( regs );
    w->len1 -= w->nout;
    w->nout  = 0;
    SET_GR_A( w->r1,     regs, w->addr1 );
    SET_GR_A( w->r1 + 1, regs, w->len1  );
    if (!w->mm)
    {
        w->addr2 = (w->addr2 + w->nold) & ADDRESS_MAXWRAP( regs );
        w->len2 -= w->nold;
        w->nold  = 0;
        SET_GR_A( w->r2,     regs, w->addr2 );
        SET_GR_A( w->r2 + 1, regs, w->len2  );
    }
}

/*-------------------------------------------------------------------*/
/* Fetch bytes from..to-1 of the current record of a list            */
/*-------------------------------------------------------------------*/
static void ARCH_DEP( sortl_fetch_rec )( SORTL_WORK* w, int n, U32 from, U32 to, REGS* regs )
{
    if (w->used[n] + to > SORTL_WINDOW)
        ARCH_DEP( sortl_commit )( w, true, regs );
    ARCH_DEP( sortl_fetch )( w->rec[n] + from, fetch_dw( PB_LIST_ADDR( w->pb, n )) + w->used[n] + from,
                             to - from, 1, regs );
}

/*-------------------------------------------------------------------*/
/* Fetch the current record of a list. False if it is incomplete.    */
/*-------------------------------------------------------------------*/
static bool ARCH_DEP( sortl_load )( SORTL_WORK* w, int n, REGS* regs )
{
    U64  left = fetch_dw( PB_LIST_LEN( w->pb, n )) - w->used[n];
    U32  len  = w->fixed;

    if (left < len)
        return false;

    if (len <= SORTL_WINDOW)
        ARCH_DEP( sortl_fetch_rec )( w, n, 0, len, regs );

    if (w->var)
    {
        if (len <= SORTL_WINDOW)
            len += fetch_hw( w->rec[n] + len - 2 );

        if ((len & 7) || len > SORTL_WINDOW)
        {
            /* The list address has to designate the errant record */
            if (w->nout)
                ARCH_DEP( sortl_commit )( w, true, regs );
            regs->dxc = DXC_DECIMAL;    /* (also general operand)    */
            ARCH_DEP( program_interrupt )( regs, PGM_DATA_EXCEPTION );
        }

        if (left < len)
            return false;
        ARCH_DEP( sortl_fetch_rec )( w, n, w->fixed, len, regs );
    }

    w->len[n] = len;
    return true;
}

/*-------------------------------------------------------------------*/
/* The operation ends because of an incomplete list                  */
/*-------------------------------------------------------------------*/
static void ARCH_DEP( sortl_incomplete )( SORTL_WORK* w, int n, REGS* regs )
{
    w->pb[ PB_IILF ] |= PB_IILF_ON;
    w->pb[ PB_IILN ]  = (BYTE) n;
    ARCH_DEP( sortl_commit )( w, true, regs );
    regs->psw.cc = 2;
}

/*-------------------------------------------------------------------*/
/* Function codes 1 and 2: sort                                      */
/*-------------------------------------------------------------------*/
static void ARCH_DEP( sortl_sort )( SORTL_WORK* w, REGS* regs )
{
    BYTE*  pb    = w->pb;
    BYTE   eilcl = pb[ PB_EILCL ] & (PB_EILCL_0 | PB_EILCL_N);
    U64    total = 0;                   /* Bytes stored              */
    U32    i, len;
    int    n, cc;
    bool   new_list;

    w->nout = w->nold = w->nheap = w->cur = 0;
    w->open = !w->mm
        && (pb[ PB_FLAGS ] & PB_CF) && pb[ PB_MVN ] == SORTL_MODEL
        && (pb[ CSB_FLAGS ] & CSB_OPEN);
    w->oaddr = fetch_dw( pb + CSB_ADDR );
    w->olen  = fetch_dw( pb + CSB_LEN  );

    pb[ PB_EILCL ] &= ~PB_EILF;
    pb[ PB_IILF  ] &= ~PB_IILF_ON;
    pb[ PB_EILN  ]  = pb[ PB_IILN ] = 0;

    for (i=0; i < w->nlists; i++)
    {
        w->used[i] = 0;
        if (fetch_dw( PB_LIST_LEN( pb, i )))
            w->heap[ w->nheap++ ] = (BYTE) i;
    }

    /* (not possible unless the program has changed operand 2)       */
    if (w->open && w->len2 < SORTL_OLD)
    {
        ARCH_DEP( sortl_commit )( w, true, regs );
        regs->psw.cc = 1;
        return;
    }

    if (w->open)
        ARCH_DEP( sortl_fetch )( w->prev, fetch_dw( pb + PB_CRRB ) & ~(U64) 0xFFF, w->key, 1, regs );

    for (i=0; i < w->nheap; i++)
    {
        n = w->heap[i];
        if (!ARCH_DEP( sortl_load )( w, n, regs ))
        {
            ARCH_DEP( sortl_incomplete )( w, n, regs );
            return;
        }
        sortl_set_run( w, n );
    }
    for (i = w->nheap / 2; i-- > 0; )
        sortl_sift( w, i );

    /* Each iteration is a unit of operation */
    for (cc=0; w->nheap; )
    {
        n   = w->heap[0];
        len = w->len[n];
        new_list = !w->mm && (!w->open || w->run[n] != w->cur);

        if (len > w->len1 - w->nout)
        {
            cc = 1;
            break;
        }

        /* There must be room to end the open list and the new one too */
        if (new_list && w->nold + (w->open ? 2 : 1) * SORTL_OLD > w->len2)
        {
            cc = 1;
            break;
        }

        /* Keep room to end two lists, so that the end of the operation
           is stored at once: if a list was stored as empty before an
           access exception, its condition code 2 would be lost      */
        if (w->nout + len > SORTL_WINDOW || w->nold + 2 * SORTL_OLD > SORTL_WINDOW)
            ARCH_DEP( sortl_commit )( w, true, regs );

        /* Fewer than 4K more bytes can be stored after a PER storage-
           alteration event. All that was sorted is already stored if
           the event comes from this commit or from loading a record */
        if (OPEN_IC_PER_SA( regs ))
        {
            regs->psw.cc = 3;
            return;
        }

        if (new_list)
        {
            if (w->open)
                sortl_close( w );
            w->open  = true;
            w->oaddr = (w->addr1 + w->nout) & ADDRESS_MAXWRAP( regs );
            w->olen  = 0;
            w->cur   = w->run[n];
        }

        memcpy( w->out + w->nout, w->rec[n], len );
        memcpy( w->prev, w->rec[n], w->key );
        w->nout    += len;
        w->olen    += len;
        w->used[n] += len;
        total      += len;

        if (fetch_dw( PB_LIST_LEN( pb, n )) == w->used[n])
        {
            w->heap[0] = w->heap[ --w->nheap ];
            if (w->nheap && (eilcl & (n ? PB_EILCL_N : PB_EILCL_0)))
            {
                if (eilcl == (PB_EILCL_0 | PB_EILCL_N))
                {
                    pb[ PB_EILCL ] |= PB_EILF;
                    pb[ PB_EILN  ]  = (BYTE) n;
                }
                cc = 2;
                break;
            }
        }

        if (total >= SORTL_MAX && w->nheap)
        {
            cc = 3;
            break;
        }

        if (w->nheap)
        {
            if (w->heap[0] == n)
            {
                if (!ARCH_DEP( sortl_load )( w, n, regs ))
                {
                    ARCH_DEP( sortl_incomplete )( w, n, regs );
                    return;
                }
                sortl_set_run( w, n );
            }
            sortl_sift( w, 0 );
        }
    }

    /* The open list goes on only after cc 3 or when a list has to be
       filled by the program */
    if (w->open && cc != 3 && !(pb[ PB_EILCL ] & PB_EILF))
        sortl_close( w );

    ARCH_DEP( sortl_commit )( w, cc != 0, regs );
    regs->psw.cc = cc;
}

/*-------------------------------------------------------------------*/
/* Fetch and check the parameter block                               */
/*-------------------------------------------------------------------*/
static bool ARCH_DEP( sortl_fetch_pb )( SORTL_WORK* w, bool var, REGS* regs )
{
    BYTE*  pb = w->pb;
    VADR   addr = GR_A( 1, regs );
    U32    n, nis, pay;

    ARCH_DEP( sortl_fetch )( pb, addr, 8, 1, regs );
    switch (pb[ PB_PBVN ])
    {
        case 0x20: nis =  32; break;
        case 0x10: nis =  64; break;
        case 0x08: nis = 128; break;
        default:   return false;
    }
    if (pb[ PB_PBVN + 1 ] & 0x0F)       /* Only format 0 exists      */
        return false;

    w->pbsize = PB_SIZE( nis );
    ARCH_DEP( sortl_fetch )( pb + 8, addr + 8, w->pbsize - 8, 1, regs );

    w->desc   = (pb[ PB_FLAGS ] & PB_SO) != 0;
    w->key    = fetch_hw( pb + PB_KEY );
    w->nlists = (pb[ PB_AILCC ] & 0x7F) + 1;
    pay       = var ? 0 : fetch_hw( pb + PB_PAYLOAD );
    w->var    = var;
    w->fixed  = w->key + (var ? 8 : pay);

    if (0
        || !w->key || (w->key & 7) || w->key > SORTL_WINDOW
        || (pay & 7) || w->key + pay > SORTL_WINDOW
        || w->nlists > nis
    )
        return false;

    for (n=0; n < w->nlists; n++)
        if (fetch_dw( PB_LIST_ADDR( pb, n )) & 7)
            return false;
    return true;
}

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
    SORTL_WORK*  w;                     /* Work area                 */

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

    if (!(w = sortl_get_work( regs )))
    {
        regs->psw.cc = 3;               /* Nothing processed: retry  */
        return;
    }

    if (!ARCH_DEP( sortl_fetch_pb )( w, fc == SORTL_FC_SVLR, regs ))
    {
        regs->dxc = DXC_DECIMAL;        /* (also general operand)    */
        ARCH_DEP( program_interrupt )( regs, PGM_DATA_EXCEPTION );
    }

    PER_ZEROADDR_LCHECK( regs, r1, r1 + 1 );
    if (!mm)
        PER_ZEROADDR_LCHECK( regs, r2, r2 + 1 );

    w->mm    = mm;
    w->r1    = r1;
    w->r2    = r2;
    w->addr1 = GR_A( r1,     regs ) & ADDRESS_MAXWRAP( regs );
    w->len1  = GR_A( r1 + 1, regs );
    w->addr2 = GR_A( r2,     regs ) & ADDRESS_MAXWRAP( regs );
    w->len2  = GR_A( r2 + 1, regs );

    ARCH_DEP( sortl_sort )( w, regs );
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
