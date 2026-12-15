/* DFLTCC_CODEC.H (C) and others 2026                                */
/*              DEFLATE (RFC 1951) codec for DFLTCC                  */
/*                                                                   */
/*   Released under "The Q Public License Version 1"                 */
/*   (http://www.hercules-390.org/herclic.html) as modifications to  */
/*   Hercules.                                                       */

/*-------------------------------------------------------------------*/
/* Used by dfltcc.c and, against zlib, by dfltcc_codec_test.c.       */
/*                                                                   */
/* zlib itself can not be used: it neither compresses with a given   */
/* Huffman table nor generates one by itself, and it rejects the     */
/* under-full Huffman trees which the architecture accepts.          */
/*                                                                   */
/* Bit positions count from the rightmost bit of the first byte. The */
/* error codes are the architected OESC values.                      */
/*-------------------------------------------------------------------*/

#ifndef _DFLTCC_CODEC_H_
#define _DFLTCC_CODEC_H_

#define DFLTCC_HIST         32768       /* Maximum history length    */
#define DFLTCC_CHUNK        65536       /* Bytes per execution       */
#define DFLTCC_PEND         288         /* Longest element, bytes    */

#define DFLTCC_NLL          288         /* Literal/length symbols    */
#define DFLTCC_NDIST        32          /* Distance symbols          */
#define DFLTCC_NCL          19          /* Code length symbols       */
#define DFLTCC_EOB          256         /* End-of-block symbol       */
#define DFLTCC_FASTBITS     9           /* Direct lookup code length */

/*-------------------------------------------------------------------*/
/* Symbol definitions of RFC 1951                                    */
/*-------------------------------------------------------------------*/
static const uint16_t dfltcc_len_base[29] = { 3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,
    35,43,51,59,67,83,99,115,131,163,195,227,258 };
static const uint8_t  dfltcc_len_extra[29] = { 0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,
    3,3,3,3,4,4,4,4,5,5,5,5,0 };
static const uint16_t dfltcc_dist_base[30] = { 1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,
    257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577 };
static const uint8_t  dfltcc_dist_extra[30] = { 0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,
    7,7,8,8,9,9,10,10,11,11,12,12,13,13 };
static const uint8_t  dfltcc_cl_order[ DFLTCC_NCL ] = { 16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15 };

/*-------------------------------------------------------------------*/
/* Canonical Huffman code                                            */
/*-------------------------------------------------------------------*/
typedef struct DFLTCC_HUFF
{
    uint8_t   len  [ DFLTCC_NLL ];      /* Code lengths, 0 = no code */
    uint16_t  code [ DFLTCC_NLL ];      /* Codes, first bit rightmost*/
    uint16_t  count[ 16 ];              /* Number of codes by length */
    uint16_t  sym  [ DFLTCC_NLL ];      /* Symbols in code order     */
    uint16_t  fast [ 1 << DFLTCC_FASTBITS ];  /* symbol << 4 | length*/
}
DFLTCC_HUFF;

typedef struct DFLTCC_DHT
{
    DFLTCC_HUFF  ll;                    /* Literals, EOB, lengths    */
    DFLTCC_HUFF  dist;                  /* Distances                 */
}
DFLTCC_DHT;

/* Build the codes from h->len. Returns 0 if the tree is over-full.  */
static int dfltcc_huff_build( DFLTCC_HUFF* h, int n )
{
    uint16_t  next[ 16 ], offs[ 16 ];
    int       i, j, left = 1;

    memset( h->count, 0, sizeof( h->count ));
    memset( h->fast,  0, sizeof( h->fast  ));

    for (i=0; i < n; i++)
        h->count[ h->len[i] ]++;
    h->count[0] = 0;

    for (i=1; i < 16; i++)
        if ((left = (left << 1) - h->count[i]) < 0)
            return 0;

    next[0] = offs[0] = 0;
    for (i=1; i < 16; i++)
    {
        next[i] = (uint16_t) ((next[i-1] + h->count[i-1]) << 1);
        offs[i] = offs[i-1] + h->count[i-1];
    }

    for (i=0; i < n; i++)
    {
        int  len = h->len[i];
        int  code, rev = 0;

        if (!len)
            continue;

        h->sym[ offs[len]++ ] = (uint16_t) i;
        for (code = next[len]++, j=0; j < len; j++, code >>= 1)
            rev = (rev << 1) | (code & 1);
        h->code[i] = (uint16_t) rev;

        if (len <= DFLTCC_FASTBITS)
            for (j=rev; j < (1 << DFLTCC_FASTBITS); j += 1 << len)
                h->fast[j] = (uint16_t) (i << 4 | len);
    }
    return 1;
}

/* Decode one symbol from the rightmost "avail" bits. Returns its    */
/* length, 0 if the code is not defined, -1 if more bits are needed. */
static int dfltcc_huff_decode( const DFLTCC_HUFF* h, uint64_t bits, uint64_t avail, int* sym )
{
    int  code = 0, first = 0, index = 0, len;
    int  f = h->fast[ bits & ((1 << DFLTCC_FASTBITS) - 1) ];

    if (f)
    {
        *sym = f >> 4;
        return (uint64_t)(f & 15) <= avail ? (f & 15) : -1;
    }

    for (len=1; len < 16; len++, bits >>= 1)
    {
        if ((uint64_t) len > avail)
            return -1;
        code |= (int)(bits & 1);
        if (code - first < h->count[ len ])
        {
            *sym = h->sym[ index + code - first ];
            return len;
        }
        index += h->count[ len ];
        first  = (first + h->count[ len ]) << 1;
        code <<= 1;
    }
    return 0;
}

/* At least 56 bits from bit position "pos", zeros after "end"       */
static uint64_t dfltcc_peek( const uint8_t* p, uint64_t pos, uint64_t end )
{
    uint64_t  v = 0, i = pos >> 3, n = (end + 7) >> 3;
    int       s;

    for (s=0; s < 64 && i < n; s += 8)
        v |= (uint64_t) p[ i++ ] << s;
    return v >> (pos & 7);
}

/*-------------------------------------------------------------------*/
/* Huffman tables                                                    */
/*-------------------------------------------------------------------*/
static void dfltcc_dht_fixed( DFLTCC_DHT* dht )
{
    memset( dht->ll.len +   0, 8, 144 );
    memset( dht->ll.len + 144, 9, 112 );
    memset( dht->ll.len + 256, 7,  24 );
    memset( dht->ll.len + 280, 8,   8 );
    memset( dht->dist.len,     5, DFLTCC_NDIST );
    dfltcc_huff_build( &dht->ll,   DFLTCC_NLL   );
    dfltcc_huff_build( &dht->dist, DFLTCC_NDIST );
}

/* Returns 0, the OESC, or -1 if more bits are needed. "used" is the */
/* number of bits of the compressed table, starting with HLIT.       */
static int dfltcc_dht_parse( const uint8_t* buf, uint64_t bitpos, uint64_t bitend,
                             DFLTCC_DHT* dht, uint32_t* used )
{
    uint8_t   lens[ DFLTCC_NLL + DFLTCC_NDIST ];
    uint64_t  pos = bitpos, v;
    int       nll, ndist, ncl, i, n, sym = 0, rep;

    if (bitend - pos < 14)
        return -1;
    v = dfltcc_peek( buf, pos, bitend );
    nll   = (int)(v       & 31) + 257;
    ndist = (int)(v >>  5 & 31) + 1;
    ncl   = (int)(v >> 10 & 15) + 4;
    pos += 14;

    if (nll   > 286) return 0x22;
    if (ndist > 30 ) return 0x23;
    if (bitend - pos < (uint64_t) ncl * 3)
        return -1;

    /* The distance tree is built last: borrow it for the code lengths */
    memset( dht->dist.len, 0, sizeof( dht->dist.len ));
    for (i=0; i < ncl; i++, pos += 3)
        dht->dist.len[ dfltcc_cl_order[i] ] = dfltcc_peek( buf, pos, bitend ) & 7;
    if (!dfltcc_huff_build( &dht->dist, DFLTCC_NCL ))
        return 0x24;

    for (i=0; i < nll + ndist; )
    {
        uint64_t  avail = bitend - pos;

        v = dfltcc_peek( buf, pos, bitend );
        n = dfltcc_huff_decode( &dht->dist, v, avail, &sym );
        if (n < 0)
            return -1;
        if (!n)
            return i < 257 ? 0x27 : 0x29;

        if (sym < 16)
        {
            lens[ i++ ] = (uint8_t) sym;
            pos += n;
            continue;
        }
        if (sym == 16 && !i)
            return 0x26;

        rep = sym == 16 ? 2 : sym == 17 ? 3 : 7;        /* extra bits */
        if (avail < (uint64_t)(n + rep))
            return -1;
        pos += n + rep;
        rep  = (int)(v >> n & ((1 << rep) - 1)) + (sym == 18 ? 11 : 3);
        if (i + rep > nll + ndist)
            return 0x2A;
        memset( lens + i, sym == 16 ? lens[ i-1 ] : 0, rep );
        i += rep;
    }

    if (!lens[ DFLTCC_EOB ])
        return 0x28;

    memset( dht->ll.len,   0, sizeof( dht->ll.len   ));
    memset( dht->dist.len, 0, sizeof( dht->dist.len ));
    memcpy( dht->ll.len,   lens,       nll   );
    memcpy( dht->dist.len, lens + nll, ndist );
    if (!dfltcc_huff_build( &dht->ll,   DFLTCC_NLL   )) return 0x2B;
    if (!dfltcc_huff_build( &dht->dist, DFLTCC_NDIST )) return 0x2D;

    *used = (uint32_t)(pos - bitpos);
    return 0;
}

/*-------------------------------------------------------------------*/
/* Expansion                                                         */
/*-------------------------------------------------------------------*/
enum { DFLTCC_BOUNDARY, DFLTCC_STORED, DFLTCC_FIXED, DFLTCC_DYNAMIC };  /* phase */

typedef struct DFLTCC_XPND
{
    const uint8_t*  in;                 /* Compressed data           */
    uint64_t        bitpos, bitend;     /* Next bit, end of the data */
    uint8_t*        win;                /* History, then the output  */
    uint32_t        outpos, outend;     /* Next byte, end of output  */
    uint32_t        hist;               /* History before outpos     */
    uint8_t         phase;              /* Where in a block          */
    uint8_t         bfinal;             /* Last block of the set     */
    uint16_t        stored;             /* Bytes left, stored block  */
    uint16_t        mlen, mdist;        /* Unfinished string copy    */
    uint8_t         cdht[ DFLTCC_PEND ];/* Compressed dynamic table  */
    uint16_t        cdhtl;              /* and its length in bits    */
    DFLTCC_DHT*     dht;                /* Table of the current block*/
    int             oesc;               /* Reason of DX_ERROR        */
}
DFLTCC_XPND;

enum { DX_DONE, DX_NEEDIN, DX_NEEDOUT, DX_ERROR };

static int dfltcc_xerror( DFLTCC_XPND* x, int oesc )
{
    x->oesc = oesc;
    return DX_ERROR;
}

static void dfltcc_xadd( DFLTCC_XPND* x, uint32_t n )
{
    x->outpos += n;
    x->hist   += n;
    if (x->hist > DFLTCC_HIST)
        x->hist = DFLTCC_HIST;
}

/* Block header with LEN and NLEN or the dynamic table: one element  */
static int dfltcc_xblock( DFLTCC_XPND* x )
{
    uint64_t  pos = x->bitpos, v;
    uint32_t  used, i;
    int       rc, type;

    if (x->bitend - pos < 3)
        return DX_NEEDIN;
    v = dfltcc_peek( x->in, pos, x->bitend );
    type = (int)(v >> 1 & 3);
    pos += 3;

    switch (type)
    {
    case 0:
        pos = (pos + 7) & ~(uint64_t) 7;
        if (x->bitend < pos + 32)
            return DX_NEEDIN;
        i = (uint32_t) dfltcc_peek( x->in, pos, x->bitend );
        if ((i & 0xFFFF) != (~i >> 16))
            return dfltcc_xerror( x, 0x12 );
        x->stored = (uint16_t) i;
        pos += 32;
        break;

    case 1:
        dfltcc_dht_fixed( x->dht );
        break;

    case 2:
        rc = dfltcc_dht_parse( x->in, pos, x->bitend, x->dht, &used );
        if (rc < 0)
            return DX_NEEDIN;
        if (rc)
            return dfltcc_xerror( x, rc );
        memset( x->cdht, 0, sizeof( x->cdht ));
        for (i=0; i < used; i += 8)
            x->cdht[ i/8 ] = (uint8_t) dfltcc_peek( x->in, pos + i, pos + used );
        if (used & 7)
            x->cdht[ used/8 ] &= (1 << (used & 7)) - 1;
        x->cdhtl = (uint16_t) used;
        pos += used;
        break;

    default:
        return dfltcc_xerror( x, 0x11 );
    }

    x->bfinal = v & 1;
    x->phase  = (uint8_t)(DFLTCC_STORED + type);
    x->bitpos = pos;
    return DX_DONE;
}

/* Literal, end-of-block or duplicate string: one element            */
static int dfltcc_xsymbol( DFLTCC_XPND* x )
{
    uint64_t  avail = x->bitend - x->bitpos;
    uint64_t  v = dfltcc_peek( x->in, x->bitpos, x->bitend );
    uint32_t  mlen, mdist;
    int       sym = 0, n, total;

    n = dfltcc_huff_decode( &x->dht->ll, v, avail, &sym );
    if (n < 0)
        return DX_NEEDIN;
    if (!n || sym > 285)
        return dfltcc_xerror( x, 0x31 );
    total = n;

    if (sym == DFLTCC_EOB)
    {
        x->phase = DFLTCC_BOUNDARY;
        x->bitpos += total;
        return DX_DONE;
    }

    if (sym < DFLTCC_EOB)
    {
        if (x->outpos >= x->outend)
            return DX_NEEDOUT;
        x->win[ x->outpos ] = (uint8_t) sym;
        dfltcc_xadd( x, 1 );
        x->bitpos += total;
        return DX_DONE;
    }

    sym -= 257;
    v >>= n;
    n = dfltcc_len_extra[ sym ];
    mlen = dfltcc_len_base[ sym ] + (uint32_t)(v & ((1u << n) - 1));
    v >>= n;
    total += n;
    if (avail < (uint64_t) total)
        return DX_NEEDIN;

    n = dfltcc_huff_decode( &x->dht->dist, v, avail - total, &sym );
    if (n < 0)
        return DX_NEEDIN;
    if (!n || sym > 29)
        return dfltcc_xerror( x, 0x32 );
    v >>= n;
    total += n;
    n = dfltcc_dist_extra[ sym ];
    mdist = dfltcc_dist_base[ sym ] + (uint32_t)(v & ((1u << n) - 1));
    total += n;
    if (avail < (uint64_t) total)
        return DX_NEEDIN;

    if (mdist > x->hist)
        return dfltcc_xerror( x, 0x40 );
    if (x->outpos >= x->outend)
        return DX_NEEDOUT;

    x->mlen  = (uint16_t) mlen;
    x->mdist = (uint16_t) mdist;
    x->bitpos += total;
    return DX_DONE;
}

/* Expand until the end of the set or until more input or output is  */
/* needed. Always stops between elements; after DX_NEEDIN the bits   */
/* left are the beginning of one element.                            */
static int dfltcc_expand( DFLTCC_XPND* x )
{
    for (;;)
    {
        int  rc = DX_DONE;

        if (x->mlen)
        {
            uint32_t        n    = x->outend - x->outpos;
            uint8_t*        to   = x->win + x->outpos;
            const uint8_t*  from = to - x->mdist;

            if (!n)
                return DX_NEEDOUT;
            /* (only possible with a modified continuation state) */
            if (!x->mdist || x->mdist > x->hist)
                return dfltcc_xerror( x, 0xFF );
            if (n > x->mlen)
                n = x->mlen;
            x->mlen -= (uint16_t) n;
            dfltcc_xadd( x, n );
            while (n--)                 /* (the strings may overlap) */
                *to++ = *from++;
        }
        else if (x->phase == DFLTCC_BOUNDARY)
        {
            if (x->bfinal)
                return DX_DONE;
            rc = dfltcc_xblock( x );
        }
        else if (x->phase == DFLTCC_STORED)
        {
            uint64_t  n = (x->bitend - x->bitpos) / 8;

            if (!x->stored)
            {
                x->phase = DFLTCC_BOUNDARY;
                continue;
            }
            if (!n)
                return DX_NEEDIN;
            if (n > x->stored)
                n = x->stored;
            if (n > x->outend - x->outpos)
                n = x->outend - x->outpos;
            if (!n)
                return DX_NEEDOUT;
            memcpy( x->win + x->outpos, x->in + x->bitpos / 8, (size_t) n );
            x->stored -= (uint16_t) n;
            x->bitpos += n * 8;
            dfltcc_xadd( x, (uint32_t) n );
        }
        else
            rc = dfltcc_xsymbol( x );

        if (rc != DX_DONE)
            return rc;
    }
}

/*-------------------------------------------------------------------*/
/* Duplicate strings, found with chains of 3 byte hashes             */
/*-------------------------------------------------------------------*/
#define DFLTCC_HASHBITS     13
#define DFLTCC_MAXCHAIN     32          /* Candidates to examine     */

typedef struct DFLTCC_LZ
{
    const uint8_t*  win;                /* History, then the source  */
    uint32_t        next;               /* Next position to add      */
    uint32_t        head[ 1 << DFLTCC_HASHBITS ];  /* Position + 1   */
    uint32_t        prev[ DFLTCC_HIST + DFLTCC_CHUNK ];
}
DFLTCC_LZ;

static void dfltcc_lz_init( DFLTCC_LZ* lz, const uint8_t* win )
{
    lz->win  = win;
    lz->next = 0;
    memset( lz->head, 0, sizeof( lz->head ));
}

/* Find the longest string for "pos", which must not decrease from   */
/* one call to the next. Returns 0 or the length, 3 to 258.          */
static uint32_t dfltcc_lz_match( DFLTCC_LZ* lz, uint32_t pos, uint32_t end, uint32_t* dist )
{
    const uint8_t*  w   = lz->win;
    uint32_t        max = end - pos < 258 ? end - pos : 258;
    uint32_t        best = 2, p, n, h = 0;
    int             chain = DFLTCC_MAXCHAIN;

    if (max < 3)
        return 0;

    for (; lz->next <= pos; lz->next++)
    {
        p = lz->next;
        h = (w[p] | (uint32_t) w[p+1] << 8 | (uint32_t) w[p+2] << 16)
          * 0x9E3779B1u >> (32 - DFLTCC_HASHBITS);
        lz->prev[p] = lz->head[h];
        lz->head[h] = p + 1;
    }

    for (p = lz->prev[ pos ]; p && pos - (p-1) <= DFLTCC_HIST && chain--; p = lz->prev[ p-1 ])
    {
        const uint8_t*  q = w + p - 1;

        if (q[ best ] != w[ pos + best ])
            continue;
        for (n=0; n < max && q[n] == w[ pos + n ]; n++);
        if (n > best)
        {
            best  = n;
            *dist = pos - (p-1);
            if (n == max)
                break;
        }
    }
    return best > 2 ? best : 0;
}

static int dfltcc_len_sym( uint32_t len )               /* 0 to 28   */
{
    int  s = 28;
    while (dfltcc_len_base[s] > len) s--;
    return s;
}

static int dfltcc_dist_sym( uint32_t dist )             /* 0 to 29   */
{
    int  s = 29;
    while (dfltcc_dist_base[s] > dist) s--;
    return s;
}

/*-------------------------------------------------------------------*/
/* Generation of a dynamic-Huffman table                             */
/*-------------------------------------------------------------------*/

/* Add the rightmost "n" bits of "v", where the others must be zero  */
static void dfltcc_put( uint8_t* out, uint64_t* pos, uint32_t v, int n )
{
    int  used, k;

    for (; n > 0; n -= k, v >>= k, *pos += k)
    {
        uint8_t*  p = out + (*pos >> 3);

        used = (int)(*pos & 7);
        k = 8 - used < n ? 8 - used : n;
        *p = (uint8_t)((*p & ((1 << used) - 1)) | v << used);
    }
}

/* Code lengths of a complete tree, for at least two used symbols    */
static void dfltcc_huff_lengths( const uint32_t* freq, int n, int limit, uint8_t* len )
{
    uint32_t  f[ DFLTCC_NLL ], w[ 2 * DFLTCC_NLL ];
    uint16_t  up[ 2 * DFLTCC_NLL ];
    int       i, j, k, nodes, longest;

    memcpy( f, freq, n * sizeof( f[0] ));
    do
    {
        memcpy( w, f, n * sizeof( w[0] ));
        for (nodes = n; ; nodes++)
        {
            /* Join the two nodes with the lowest weights (0 = joined or unused) */
            for (i = j = -1, k=0; k < nodes; k++)
            {
                if (!w[k])
                    continue;
                if      (i < 0 || w[k] < w[i]) j = i, i = k;
                else if (j < 0 || w[k] < w[j]) j = k;
            }
            if (j < 0)
                break;
            w[ nodes ] = w[i] + w[j];
            w[i] = w[j] = 0;
            up[i] = up[j] = (uint16_t) nodes;
        }

        for (longest=0, k=0; k < n; k++)
        {
            j = 0;
            if (f[k])
                for (i=k; i != nodes - 1; i = up[i]) j++;
            len[k] = (uint8_t) j;
            if (j > longest)
                longest = j;
            f[k] = (f[k] + 1) / 2;      /* for the next try, if any  */
        }
    }
    while (longest > limit);
}

/* Generate a table for "len" bytes and return its length in bits    */
static uint32_t dfltcc_gdht( DFLTCC_LZ* lz, const uint8_t* src, uint32_t len,
                             int nonuniversal, uint8_t* cdht )
{
    uint32_t  f[ 286 ], fd[ 30 ], fc[ DFLTCC_NCL ] = {0};
    uint32_t  pos, n, dist = 0;
    uint64_t  bits = 0;
    uint8_t   lens[ 286 + 30 ], sym[ 286 + 30 ], rep[ 286 + 30 ];
    int       i, k, nsym = 0, ncl = DFLTCC_NCL;
    DFLTCC_HUFF  cl;

    for (i=0; i < 286; i++) f [i] = i < 256 && nonuniversal ? 0 : 1;
    for (i=0; i < 30;  i++) fd[i] = 1;

    dfltcc_lz_init( lz, src );
    for (pos=0; pos < len; pos += n)
        if ((n = dfltcc_lz_match( lz, pos, len, &dist )))
        {
            f [ 257 + dfltcc_len_sym( n ) ]++;
            fd[ dfltcc_dist_sym( dist )   ]++;
        }
        else
        {
            f[ src[ pos ] ]++;
            n = 1;
        }

    dfltcc_huff_lengths( f,  286, 15, lens );
    dfltcc_huff_lengths( fd, 30,  15, lens + 286 );

    /* Run-length encoding of the code lengths */
    for (i=0; i < 286 + 30; i += k, nsym++)
    {
        for (k=1; i + k < 286 + 30 && lens[i+k] == lens[i] && k < 138; k++);

        if (!lens[i] && k >= 3)
        {
            sym[ nsym ] = k < 11 ? 17 : 18;
            rep[ nsym ] = (uint8_t)(k < 11 ? k - 3 : k - 11);
        }
        else if (i && lens[i] == lens[i-1] && k >= 3)
        {
            if (k > 6)
                k = 6;
            sym[ nsym ] = 16;
            rep[ nsym ] = (uint8_t)(k - 3);
        }
        else
        {
            k = 1;
            sym[ nsym ] = lens[i];
        }
        fc[ sym[ nsym ] ]++;
    }

    memset( &cl, 0, sizeof( cl ));
    dfltcc_huff_lengths( fc, DFLTCC_NCL, 7, cl.len );
    dfltcc_huff_build( &cl, DFLTCC_NCL );
    while (ncl > 4 && !cl.len[ dfltcc_cl_order[ ncl - 1 ]])
        ncl--;

    memset( cdht, 0, DFLTCC_PEND );
    dfltcc_put( cdht, &bits, 29 | 29 << 5 | (ncl - 4) << 10, 14 );
    for (i=0; i < ncl; i++)
        dfltcc_put( cdht, &bits, cl.len[ dfltcc_cl_order[i] ], 3 );
    for (i=0; i < nsym; i++)
    {
        dfltcc_put( cdht, &bits, cl.code[ sym[i] ], cl.len[ sym[i] ] );
        if (sym[i] > 15)
            dfltcc_put( cdht, &bits, rep[i], sym[i] == 16 ? 2 : sym[i] == 17 ? 3 : 7 );
    }
    return (uint32_t) bits;
}

/*-------------------------------------------------------------------*/
/* Compression                                                       */
/*-------------------------------------------------------------------*/
typedef struct DFLTCC_CMPR
{
    const uint8_t*     win;             /* History, then the source  */
    uint32_t           pos, end;        /* Next byte, end of source  */
    uint8_t*           out;             /* Compressed data           */
    uint64_t           bitpos, cap;     /* Next bit, bits that fit   */
    const DFLTCC_DHT*  dht;
    DFLTCC_LZ*         lz;
    int                oesc;            /* Reason of DC_ERROR        */
}
DFLTCC_CMPR;

enum { DC_DONE, DC_NEEDOUT, DC_ERROR };

/* Compress until the end of the source or until "cap" is reached.   */
/* The last symbol may exceed "cap": up to 48 bits.                  */
static int dfltcc_compress( DFLTCC_CMPR* c )
{
    const DFLTCC_HUFF*  ll   = &c->dht->ll;
    const DFLTCC_HUFF*  dist = &c->dht->dist;

    dfltcc_lz_init( c->lz, c->win );

    while (c->pos < c->end)
    {
        uint32_t  d = 0, n;
        int       ls, ds, lit = c->win[ c->pos ];

        if (c->bitpos >= c->cap)
            return DC_NEEDOUT;

        if ((n = dfltcc_lz_match( c->lz, c->pos, c->end, &d )))
        {
            ls = dfltcc_len_sym( n );
            ds = dfltcc_dist_sym( d );
            if (ll->len[ 257 + ls ] && dist->len[ ds ])
            {
                dfltcc_put( c->out, &c->bitpos, ll->code[ 257 + ls ], ll->len[ 257 + ls ] );
                dfltcc_put( c->out, &c->bitpos, n - dfltcc_len_base[ ls ], dfltcc_len_extra[ ls ] );
                dfltcc_put( c->out, &c->bitpos, dist->code[ ds ], dist->len[ ds ] );
                dfltcc_put( c->out, &c->bitpos, d - dfltcc_dist_base[ ds ], dfltcc_dist_extra[ ds ] );
                c->pos += n;
                continue;
            }
        }

        if (!ll->len[ lit ])
        {
            c->oesc = 0x31;
            return DC_ERROR;
        }
        dfltcc_put( c->out, &c->bitpos, ll->code[ lit ], ll->len[ lit ] );
        c->pos++;
    }
    return DC_DONE;
}

/*-------------------------------------------------------------------*/
/* Check values, same conventions as crc32() and adler32() of zlib   */
/*-------------------------------------------------------------------*/
static uint32_t dfltcc_crc32( uint32_t crc, const uint8_t* p, size_t n )
{
    static const uint32_t t[16] = {
        0x00000000, 0x1DB71064, 0x3B6E20C8, 0x26D930AC, 0x76DC4190, 0x6B6B51F4, 0x4DB26158, 0x5005713C,
        0xEDB88320, 0xF00F9344, 0xD6D6A3E8, 0xCB61B38C, 0x9B64C2B0, 0x86D3D2D4, 0xA00AE278, 0xBDBDF21C };

    crc = ~crc;
    while (n--)
    {
        crc ^= *p++;
        crc = t[ crc & 15 ] ^ (crc >> 4);
        crc = t[ crc & 15 ] ^ (crc >> 4);
    }
    return ~crc;
}

static uint32_t dfltcc_adler32( uint32_t adl, const uint8_t* p, size_t n )
{
    uint32_t  a = adl & 0xFFFF, b = adl >> 16;

    while (n)
    {
        size_t  k = n < 5552 ? n : 5552;    /* no overflow before this */

        for (n -= k; k--; )
            b += a += *p++;
        a %= 65521;
        b %= 65521;
    }
    return b << 16 | a;
}

#endif /* _DFLTCC_CODEC_H_ */
