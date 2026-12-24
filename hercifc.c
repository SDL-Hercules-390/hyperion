/* HERCIFC.H     (C) Copyright Roger Bowler, 2000-2012               */
/*               (C) Copyright James A. Pierson, 2002-2009           */
/*              Hercules Interface Configuration Program             */
/*                                                                   */
/*   Released under "The Q Public License Version 1"                 */
/*   (http://www.hercules-390.org/herclic.html) as modifications to  */
/*   Hercules.                                                       */

// Based on code originally written by Roger Bowler
// Modified to communicate via unix sockets.
//
// This module configures the TUN/TAP interface for Hercules.
// It is invoked as a setuid root program by tuntap.c
//
// The are no command line arguments anymore.
//
// Error messages are written to stderr, which is redirected to
// the Hercules message log by ctcadpt.c
//
// The exit status is zero if successful, non-zero if error.
//

#include "hstdinc.h"

#if defined(BUILD_HERCIFC)
#include "hercules.h"
#include "hercifc.h"

#define UTILITY_NAME    "hercifc"
#define UTILITY_DESC    "Hercules Network Interface Configuration Program"

#if defined( HAVE_NET_IF_UTUN_H )
#include <sys/kern_control.h>
#include <net/if_utun.h>
#include <sys/sys_domain.h>
// _APPLE_ does *not* define or use TUNSETIFF, so hercifc uses it as a 
// synthetic dummy to create an UTUN device; an ioctl() will never be run
// using this TUNSETIFF, which we here define with the Linux (Ubuntu) value
#define TUNSETIFF  _IOW('T', 202, int)

// The open_utun() routine is from Enrico Sorichetti's original in hercutun,
// as in Simon's Push Request from that.  The original was by Jonathan Levin: 
// "Simple User-Tunneling Proof of Concept - extends listing 17-15 in his book."

int open_utun(int* unit)
{
	struct sockaddr_ctl sc;
	struct ctl_info ctlInfo;
	int fd;

	memset( &ctlInfo, 0, sizeof( ctlInfo ));
	if (strlcpy( ctlInfo.ctl_name, UTUN_CONTROL_NAME, sizeof( ctlInfo.ctl_name )) >=
	    sizeof( ctlInfo.ctl_name )) {
        // "UTUN_CONTROL_NAME too long"
        FWRMSG( stderr, HHC05100, "E" );
		return -1;
	}
	fd = socket( PF_SYSTEM, SOCK_DGRAM, SYSPROTO_CONTROL );
 	
	if ( fd == -1 ) {
        // "socket(SYSPROTO_CONTROL) error: %s"
        FWRMSG( stderr, HHC05101, "E", strerror(errno) );        
		return -1;
	}
	if ( ioctl(fd, CTLIOCGINFO, &ctlInfo) == -1 ) {
        // "ioctl(CTLIOCGINFO) error: %s"
        FWRMSG( stderr, HHC05102, "E", strerror(errno) );
        close( fd );
		return -1;
	}

	sc.sc_id = ctlInfo.ctl_id;
	sc.sc_len = sizeof( sc );
	sc.sc_family = AF_SYSTEM;
	sc.ss_sysaddr = AF_SYS_CONTROL;

    if (*unit < 0) {            
        sc.sc_unit = 1;
    } else {
        sc.sc_unit = (uint32_t)(*unit + 1);
    }

    while (connect(fd, (struct sockaddr *)&sc, sizeof(sc)) < 0) {
        if (*unit < 0 && sc.sc_unit < 256 && errno == EBUSY) {
            sc.sc_unit++;
        } else {
            // "connect(AF_SYS_CONTROL) error: %s"
            FWRMSG( stderr, HHC05103, "E", strerror(errno) );        
            close( fd );
            return -1;
        }
    }

    *unit = (int)(sc.sc_unit - 1);
	return fd;
} // open_utun()

// Also send_fd() is from Enrico Sorichetti's original in hercutun,
// as in Simon's Push Request from that.  

static void send_fd( int fd, int unit )
{
    struct cmsghdr *cmsg;
    struct iovec iov[1];
    struct msghdr msg;

    cmsg = malloc( CMSG_LEN( sizeof( int )));
    if (!cmsg)
    {
        // "malloc() failed in send_fd"
        FWRMSG( stderr, HHC05104, "E" );
        exit( 6 );
    }

    memset( cmsg, 0, CMSG_LEN( sizeof( int )));
    cmsg->cmsg_level = SOL_SOCKET;
    cmsg->cmsg_type  = SCM_RIGHTS;
    cmsg->cmsg_len   = CMSG_LEN( sizeof( int ));
    *(int *) CMSG_DATA( cmsg ) = fd;

    /* Send the utun unit number as normal payload */
    iov[0].iov_base = &unit;
    iov[0].iov_len  = sizeof( unit );

    memset( &msg, 0, sizeof( msg ));
    msg.msg_name       = NULL;
    msg.msg_namelen    = 0;
    msg.msg_iov        = iov;
    msg.msg_iovlen     = 1;
    msg.msg_control    = cmsg;
    msg.msg_controllen = CMSG_LEN( sizeof( int ));
    msg.msg_flags      = 0;

    if (sendmsg( STDIN_FILENO, &msg, 0 ) < 0)
    {
        // "sendmsg() failed in send_fd: %s"
        FWRMSG( stderr, HHC05105, "E", strerror( errno ));
        exit( 7 );
    }

    free( cmsg );
} // send_fd()

#include <net/if_dl.h>

// Add or delete a route through a utun interface itself, the way
// 'route -n add [-inet6] <dst>/<pfxlen> -interface utunX' does: a
// RTM_ADD (or RTM_DELETE) routing socket message whose gateway is the
// interface's link-level address, so the route has no next hop. A
// full-length prefix (/32 or /128) is a host route. 'addr' is the
// IPv4 or IPv6 address in network byte order. Returns 0, or -1 with
// errno set (e.g. EEXIST when the route is already there, ESRCH when
// it isn't).

#define RT_ROUNDUP( a )  ((a) > 0 ? (1 + (((a) - 1) | (sizeof( uint32_t ) - 1))) \
                                  : sizeof( uint32_t ))

static int utun_route( int add, char* ifname, int af, const void* addr, int pfxlen )
{
    struct
    {
        struct rt_msghdr  hdr;
        char              space[ 3 * sizeof( struct sockaddr_storage ) ];
    }
    msg;
    struct sockaddr_storage  dst, mask;
    struct sockaddr_dl       gw;
    unsigned int             ifindex;
    BYTE                    *pdst, *pmask;
    char*                    cp;
    int                      s, i, rc, err, alen, salen, maxlen;

    if (af == AF_INET)
    {
        alen = 4;  salen = sizeof( struct sockaddr_in );   maxlen = 32;
    }
#if defined( ENABLE_IPV6 )
    else if (af == AF_INET6)
    {
        alen = 16; salen = sizeof( struct sockaddr_in6 );  maxlen = 128;
    }
#endif
    else
    {
        errno = EAFNOSUPPORT;
        return -1;
    }

    if (pfxlen < 1 || pfxlen > maxlen || !(ifindex = if_nametoindex( ifname )))
    {
        errno = EINVAL;
        return -1;
    }

    memset( &dst,  0, sizeof( dst  ));
    memset( &mask, 0, sizeof( mask ));
    dst.ss_len    = mask.ss_len    = salen;
    dst.ss_family = mask.ss_family = af;
#if defined( ENABLE_IPV6 )
    if (af == AF_INET6)
    {
        pdst  = ((struct sockaddr_in6*) &dst )->sin6_addr.s6_addr;
        pmask = ((struct sockaddr_in6*) &mask)->sin6_addr.s6_addr;
    }
    else
#endif
    {
        pdst  = (BYTE*) &((struct sockaddr_in*) &dst )->sin_addr;
        pmask = (BYTE*) &((struct sockaddr_in*) &mask)->sin_addr;
    }
    for (i = 0; i < alen; i++)
    {
        int  bits = pfxlen - i*8;
        BYTE m    = bits >= 8 ? 0xFF : bits <= 0 ? 0x00 : (BYTE)(0xFF << (8 - bits));
        pmask[i] = m;
        pdst[i]  = ((const BYTE*) addr)[i] & m;
    }

    memset( &gw, 0, sizeof( gw ));
    gw.sdl_len    = sizeof( gw );
    gw.sdl_family = AF_LINK;
    gw.sdl_index  = (u_short) ifindex;

    memset( &msg, 0, sizeof( msg ));
    msg.hdr.rtm_version = RTM_VERSION;
    msg.hdr.rtm_type    = add ? RTM_ADD : RTM_DELETE;
    msg.hdr.rtm_flags   = RTF_UP | RTF_STATIC | (pfxlen == maxlen ? RTF_HOST : 0);
    msg.hdr.rtm_addrs   = RTA_DST | RTA_GATEWAY | (pfxlen == maxlen ? 0 : RTA_NETMASK);
    msg.hdr.rtm_seq     = 1;
    msg.hdr.rtm_pid     = getpid();

    cp = msg.space;                     /* (in RTA_xxx bit order) */
    memcpy( cp, &dst, salen );          cp += RT_ROUNDUP( salen );
    memcpy( cp, &gw,  sizeof( gw ));    cp += RT_ROUNDUP( sizeof( gw ));
    if (pfxlen < maxlen)
    {
        memcpy( cp, &mask, salen );
        cp += RT_ROUNDUP( salen );
    }
    msg.hdr.rtm_msglen = (u_short)(cp - (char*) &msg);

    if ((s = socket( PF_ROUTE, SOCK_RAW, 0 )) < 0)
        return -1;
    rc  = (int) write( s, &msg, msg.hdr.rtm_msglen );
    err = errno;
    close( s );
    errno = err;
    return rc < 0 ? -1 : 0;
} // utun_route()

#include <ifaddrs.h>
#include <net/if_types.h>
#include <netinet/if_ether.h>

// Get the MAC address of an Ethernet (or Wi-Fi) interface.

static int lan_hwaddr( const char* ifname, unsigned char* mac )
{
    struct ifaddrs  *list, *ifa;
    int              found = 0;

    if (getifaddrs( &list ) < 0)
        return -1;
    for (ifa = list; ifa; ifa = ifa->ifa_next)
    {
        struct sockaddr_dl* sdl = (struct sockaddr_dl*) ifa->ifa_addr;

        if (sdl && sdl->sdl_family == AF_LINK && sdl->sdl_alen == 6
            && strcmp( ifa->ifa_name, ifname ) == 0)
        {
            memcpy( mac, LLADDR( sdl ), 6 );
            found = 1;
            break;
        }
    }
    freeifaddrs( list );
    if (!found)
    {
        errno = ENXIO;
        return -1;
    }
    return 0;
} // lan_hwaddr()

// Publish (or withdraw) a proxy ARP entry for an IPv4 address on a LAN
// interface, the way 'arp -s <addr> <ifname's MAC> pub only' does (and
// 'arp -d <addr>' undoes): a routing socket message whose destination
// is marked SIN_PROXY. That makes it an entry of its own, beside the
// host route of the same address into the utun, which an ordinary ARP
// entry couldn't be. Returns 0, or -1 with errno set (e.g. EEXIST when
// the entry is already there, ESRCH when it isn't).

static int utun_proxy4( int add, const char* ifname, const struct in_addr* addr )
{
    struct
    {
        struct rt_msghdr  hdr;
        char              space[ 2 * sizeof( struct sockaddr_storage ) ];
    }
    msg;
    struct sockaddr_inarp  dst;
    struct sockaddr_dl     gw;
    unsigned int           ifindex;
    char*                  cp;
    int                    s, rc, err;

    if (!(ifindex = if_nametoindex( ifname )))
    {
        errno = ENXIO;
        return -1;
    }

    memset( &dst, 0, sizeof( dst ));
    dst.sin_len    = sizeof( dst );
    dst.sin_family = AF_INET;
    dst.sin_addr   = *addr;
    dst.sin_other  = SIN_PROXY;

    memset( &gw, 0, sizeof( gw ));
    gw.sdl_len    = sizeof( gw );
    gw.sdl_family = AF_LINK;
    gw.sdl_index  = (u_short) ifindex;
    gw.sdl_type   = IFT_ETHER;
    if (add)
    {
        gw.sdl_alen = 6;
        if (lan_hwaddr( ifname, (unsigned char*) LLADDR( &gw )) < 0)
            return -1;
    }

    memset( &msg, 0, sizeof( msg ));
    msg.hdr.rtm_version = RTM_VERSION;
    msg.hdr.rtm_type    = add ? RTM_ADD : RTM_DELETE;
    msg.hdr.rtm_flags   = RTF_HOST | RTF_STATIC | RTF_ANNOUNCE;
    msg.hdr.rtm_addrs   = RTA_DST | (add ? RTA_GATEWAY : 0);
    msg.hdr.rtm_seq     = 1;
    msg.hdr.rtm_pid     = getpid();

    cp = msg.space;                     /* (in RTA_xxx bit order) */
    memcpy( cp, &dst, sizeof( dst ));   cp += RT_ROUNDUP( sizeof( dst ));
    if (add)
    {
        memcpy( cp, &gw, sizeof( gw ));
        cp += RT_ROUNDUP( sizeof( gw ));
    }
    msg.hdr.rtm_msglen = (u_short)(cp - (char*) &msg);

    if ((s = socket( PF_ROUTE, SOCK_RAW, 0 )) < 0)
        return -1;
    rc  = (int) write( s, &msg, msg.hdr.rtm_msglen );
    err = errno;
    close( s );
    errno = err;
    return rc < 0 ? -1 : 0;
} // utun_proxy4()

#endif // defined( HAVE_NET_IF_UTUN_H )

#if defined( HERC_TUN_PROXY ) && !defined( HAVE_NET_IF_UTUN_H )

#include <linux/netlink.h>
#include <linux/rtnetlink.h>
#include <linux/neighbour.h>

// --------------------------------------------------------------------
// tun_proxy: publish (or withdraw) a proxy ARP or NDP entry on Linux
// --------------------------------------------------------------------
// As 'ip neigh add proxy <addr> dev <ifname>' (or 'del') would, for
// IPv4 or IPv6: an RTM_NEWNEIGH (RTM_DELNEIGH) netlink message with
// NTF_PROXY. Adding an entry that's already there is no error. Returns
// 0, or -1 with errno set (e.g. ENOENT when deleting a missing entry).

static int tun_proxy( int add, const char* ifname, int af, const void* addr )
{
    struct
    {
        struct nlmsghdr  nh;
        struct ndmsg     ndm;
        char             attrs[ RTA_SPACE( 16 ) ];
    }
    req;
    struct
    {
        struct nlmsghdr  nh;
        struct nlmsgerr  err;
        char             more[ 256 ];
    }
    ans;
    struct sockaddr_nl  sa;
    struct rtattr*      rta;
    unsigned int        ifindex;
    int                 s, n, err, alen = (af == AF_INET6) ? 16 : 4;

    if (!(ifindex = if_nametoindex( ifname )))
    {
        errno = ENXIO;
        return -1;
    }

    memset( &req, 0, sizeof( req ));
    req.nh.nlmsg_len    = NLMSG_LENGTH( sizeof( struct ndmsg )) + RTA_LENGTH( alen );
    req.nh.nlmsg_type   = add ? RTM_NEWNEIGH : RTM_DELNEIGH;
    req.nh.nlmsg_flags  = NLM_F_REQUEST | NLM_F_ACK
                        | (add ? NLM_F_CREATE | NLM_F_REPLACE : 0);
    req.nh.nlmsg_seq    = 1;
    req.ndm.ndm_family  = (unsigned char) af;
    req.ndm.ndm_ifindex = (int) ifindex;
    req.ndm.ndm_state   = NUD_PERMANENT;
    req.ndm.ndm_flags   = NTF_PROXY;
    rta = (struct rtattr*)((char*) &req + NLMSG_ALIGN( NLMSG_LENGTH( sizeof( struct ndmsg ))));
    rta->rta_type = NDA_DST;
    rta->rta_len  = RTA_LENGTH( alen );
    memcpy( RTA_DATA( rta ), addr, alen );

    if ((s = socket( AF_NETLINK, SOCK_RAW, NETLINK_ROUTE )) < 0)
        return -1;
    memset( &sa, 0, sizeof( sa ));
    sa.nl_family = AF_NETLINK;
    if (sendto( s, &req, req.nh.nlmsg_len, 0, (struct sockaddr*) &sa, sizeof( sa )) < 0
        || (n = (int) recv( s, &ans, sizeof( ans ), 0 )) < 0)
    {
        err = errno;
        close( s );
        errno = err;
        return -1;
    }
    close( s );

    if (n >= (int) NLMSG_LENGTH( sizeof( struct nlmsgerr ))
        && ans.nh.nlmsg_type == NLMSG_ERROR && ans.err.error != 0)
    {
        errno = -ans.err.error;
        return -1;
    }
    return 0;
} // tun_proxy()

#endif // defined( HERC_TUN_PROXY ) && !defined( HAVE_NET_IF_UTUN_H )

#if defined( HERC_TUN_ROUTE6 ) && !defined( HAVE_NET_IF_UTUN_H )

// --------------------------------------------------------------------
// tun_route6: add or delete an IPv6 route through a Linux TUN
// --------------------------------------------------------------------
// As 'ip -6 route add <addr>/<pfxlen> dev <ifname>' (or 'del') would:
// SIOCADDRT/SIOCDELRT with a struct in6_rtmsg on an AF_INET6 socket.
// The kernel gives the route the 'ip' default metric (1024) for a
// metric of 0, both when adding and when deleting it.

static int tun_route6( int fd, int add, const char* ifname,
                       const struct in6_addr* addr, int pfxlen )
{
    struct in6_rtmsg rt;
    unsigned int     ifindex;
    int              i;

    if (pfxlen < 1 || pfxlen > 128 || !(ifindex = if_nametoindex( ifname )))
    {
        errno = EINVAL;
        return -1;
    }

    memset( &rt, 0, sizeof( rt ));
    for (i = 0; i < 16; i++)
    {
        int  bits = pfxlen - i*8;
        BYTE m    = bits >= 8 ? 0xFF : bits <= 0 ? 0x00 : (BYTE)(0xFF << (8 - bits));
        rt.rtmsg_dst.s6_addr[i] = addr->s6_addr[i] & m;
    }
    rt.rtmsg_dst_len = (unsigned short) pfxlen;
    rt.rtmsg_flags   = RTF_UP | (pfxlen == 128 ? RTF_HOST : 0);
    rt.rtmsg_ifindex = (int) ifindex;

    return ioctl( fd, add ? SIOCADDRT : SIOCDELRT, &rt );
} // tun_route6()

#endif // defined( HERC_TUN_ROUTE6 ) && !defined( HAVE_NET_IF_UTUN_H )

// --------------------------------------------------------------------
// HERCIFC program entry point
// --------------------------------------------------------------------

int main( int argc, char **argv )
{
    char*       pszProgName  = NULL;    // Name of this program
    char*       pOp          = NULL;    // Operation text
    char*       pIF          = NULL;    // -> interface name
    void*       pArg         = NULL;    // -> hifr or rtentry
    CTLREQ      ctlreq;                 // Request Buffer
    int         fd_inet;                // Socket descriptor
#if defined(ENABLE_IPV6)
    int         fd_inet6;               // Socket descriptor
#endif /* defined(ENABLE_IPV6) */
    int         fd;                     // FD for ioctl
    int         rc;                     // Return code
    pid_t       ppid;                   // Parent's PID
    int         answer;                 // 1 = write answer to stdout

    UNREFERENCED( argc );

    INITIALIZE_UTILITY( UTILITY_NAME, UTILITY_DESC, &pszProgName );

    DROP_PRIVILEGES(CAP_NET_ADMIN);

    pszProgName = strdup( argv[0] );

    if (argv[1])
    {
        sysblk.msglvl = atoi( argv[1] );

        if (argv[2])
            set_codepage_no_msgs( argv[2] );
    }

    // Must not be run from the commandline
    if( isatty( STDIN_FILENO ) )
    {
        // "%s: Must be called from within Hercules; ... exiting"
        FWRMSG( stderr, HHC00162, "E", pszProgName );
        exit( 1 );
    }

    // Obtain a socket for ioctl operations
    fd_inet = socket( AF_INET, SOCK_DGRAM, 0 );

    if( fd_inet < 0 )
    {
        // "%s: Cannot obtain %s socket: %s; ... exiting"
        FWRMSG( stderr, HHC00163, "E", pszProgName, "inet", strerror( errno ));
        exit( 2 );
    }

#if defined(ENABLE_IPV6)
    fd_inet6 = socket( AF_INET6, SOCK_DGRAM, 0 );

    if( fd_inet6 < 0 )
    {
        // "%s: Cannot obtain %s socket: %s; ... exiting"
        FWRMSG( stderr, HHC00163, "E", pszProgName, "inet6", strerror( errno ));
        fd_inet6 = fd_inet;
    }
#endif /* defined(ENABLE_IPV6) */

    ppid = getppid();

    // Process ioctl messages from Hercules
    while( 1 )
    {
        rc = read( STDIN_FILENO,
                   &ctlreq,
                   CTLREQ_SIZE );

        if( rc == -1 )
        {
            // "%s: I/O error on read: %s; ... exiting"
            FWRMSG( stderr, HHC00164, "E", pszProgName, strerror( errno ));
            close( STDIN_FILENO  );
            close( STDOUT_FILENO );
            close( STDERR_FILENO );
            exit( 3 );
        }

        if( ppid != getppid() )
        {
            sleep( 1 ); // Let other messages go first
            // "%s: Hercules disappeared!! ... exiting"
            FWRMSG( stderr, HHC00168, "E", pszProgName );
            close( STDIN_FILENO  );
            close( STDOUT_FILENO );
            close( STDERR_FILENO );
            exit( 4 );
        }

        fd = fd_inet;
        answer = 0;

        switch( ctlreq.iCtlOp )
        {

#if defined( HAVE_NET_IF_UTUN_H )

        case TUNSETIFF:
        {
            int utun_fd;
            int utun_number = -1;

            pOp  = "TUNSETIFF";
            pIF  = "utun?";
            pArg = &ctlreq.iru.hifr.ifreq;

            /* Create utun device */
            utun_fd = open_utun( &utun_number );
            if (utun_fd < 0)
            {
                // "open_utun() failed in hercifc"
                FWRMSG( stderr, HHC05106, "E" );
                break;   /* no answer, no sendmsg */
            }

            /* Log creation */
            char ifname[IFNAMSIZ];
            snprintf(ifname, sizeof(ifname), "utun%d", utun_number);
            // "%s created"
            FWRMSG(stderr, HHC05107, "I", ifname);

            /* Send utun fd + unit number to Hercules */
            send_fd( utun_fd, utun_number );

            /* No CTLREQ echo */
            rc = 0;
            break;
        }

        case SIOCAIFADDR:
            pOp  = "SIOCAIFADDR";
            pArg = &ctlreq.iru.hifr.ifaliasreq;
            pIF  = ctlreq.iru.hifr.hifr_name;
            break;

        case HERC_RTADD4:
        case HERC_RTDEL4:
        {
            /* Not an ioctl: a routing socket message (no answer) */
            int add = (ctlreq.iCtlOp == HERC_RTADD4);

            pOp = add ? "RTM_ADD inet" : "RTM_DELETE inet";
            pIF = ctlreq.iru.hifr.rt4req.ifname;
            ctlreq.iru.hifr.rt4req.ifname[ IFNAMSIZ-1 ] = 0;

            if (MLVL( DEBUG ))
            {
                // "%s: Doing %s on %s ..."
                FWRMSG( stderr, HHC00167, "D", pszProgName, pOp, pIF );
            }
            if (utun_route( add, pIF, AF_INET, &ctlreq.iru.hifr.rt4req.dst,
                            ctlreq.iru.hifr.rt4req.pfxlen ) < 0
                && !( add && errno == EEXIST)   /* (already there) */
                && !(!add && errno == ESRCH))   /* (already gone)  */
            {
                // "%s: ioctl error doing %s on %s: %d %s; ... ignoring and continuing"
                FWRMSG( stderr, HHC00166, "E", pszProgName, pOp, pIF, errno, strerror( errno ));
            }
            continue;
        }

        case HERC_PROXYADD:
        case HERC_PROXYDEL:
        {
            /* Not an ioctl: a routing socket message (no answer) */
            int add = (ctlreq.iCtlOp == HERC_PROXYADD);

            pOp = add ? "RTM_ADD proxy arp" : "RTM_DELETE proxy arp";
            pIF = ctlreq.iru.hifr.proxyreq.ifname;
            ctlreq.iru.hifr.proxyreq.ifname[ IFNAMSIZ-1 ] = 0;

            if (MLVL( DEBUG ))
            {
                // "%s: Doing %s on %s ..."
                FWRMSG( stderr, HHC00167, "D", pszProgName, pOp, pIF );
            }
            if (ctlreq.iru.hifr.proxyreq.af != AF_INET)
                errno = EAFNOSUPPORT;   /* (no proxy NDP: see hifr.h) */
            else if (utun_proxy4( add, pIF,
                     (struct in_addr*) ctlreq.iru.hifr.proxyreq.addr ) == 0)
                continue;
            if (!( add && errno == EEXIST)      /* (already there) */
                && !(!add && errno == ESRCH))   /* (already gone)  */
            {
                // "%s: ioctl error doing %s on %s: %d %s; ... ignoring and continuing"
                FWRMSG( stderr, HHC00166, "E", pszProgName, pOp, pIF, errno, strerror( errno ));
            }
            continue;
        }

#if defined(ENABLE_IPV6)
        case HERC_SIOCAIFADDR_IN6:
            pOp  = "SIOCAIFADDR_IN6";
            pArg = &ctlreq.iru.hifr.in6_aliasreq;
            pIF  = ctlreq.iru.hifr.in6_aliasreq.ifra_name;
            fd   = fd_inet6;
            break;

        case HERC_RTADD6:
        case HERC_RTDEL6:
        {
            /* Not an ioctl: a routing socket message (no answer) */
            int add = (ctlreq.iCtlOp == HERC_RTADD6);

            pOp = add ? "RTM_ADD inet6" : "RTM_DELETE inet6";
            pIF = ctlreq.iru.hifr.rt6req.ifname;
            ctlreq.iru.hifr.rt6req.ifname[ IFNAMSIZ-1 ] = 0;

            if (MLVL( DEBUG ))
            {
                // "%s: Doing %s on %s ..."
                FWRMSG( stderr, HHC00167, "D", pszProgName, pOp, pIF );
            }
            if (utun_route( add, pIF, AF_INET6, &ctlreq.iru.hifr.rt6req.dst,
                            ctlreq.iru.hifr.rt6req.pfxlen ) < 0
                && !( add && errno == EEXIST)   /* (already there) */
                && !(!add && errno == ESRCH))   /* (already gone)  */
            {
                // "%s: ioctl error doing %s on %s: %d %s; ... ignoring and continuing"
                FWRMSG( stderr, HHC00166, "E", pszProgName, pOp, pIF, errno, strerror( errno ));
            }
            continue;
        }
#endif /* defined(ENABLE_IPV6) */

#else  /* non-Apple / legacy TUNSETIFF */

#if !defined( __APPLE__ ) && !defined( FREEBSD_OR_NETBSD )
        case TUNSETIFF:
            pOp  = "TUNSETIFF";
            pArg = &ctlreq.iru.hifr.ifreq;
            pIF  = "?";
            fd = ctlreq.iProcID;
            answer = 1;
            break;
#endif

#if defined( HERC_TUN_ROUTE6 )
        case HERC_RTADD6:
        case HERC_RTDEL6:
        {
            /* An IPv6 route through the TUN (no answer) */
            int add = (ctlreq.iCtlOp == HERC_RTADD6);

            pOp = add ? "SIOCADDRT inet6" : "SIOCDELRT inet6";
            pIF = ctlreq.iru.hifr.rt6req.ifname;
            ctlreq.iru.hifr.rt6req.ifname[ IFNAMSIZ-1 ] = 0;

            if (MLVL( DEBUG ))
            {
                // "%s: Doing %s on %s ..."
                FWRMSG( stderr, HHC00167, "D", pszProgName, pOp, pIF );
            }
            if (tun_route6( fd_inet6, add, pIF, &ctlreq.iru.hifr.rt6req.dst,
                            ctlreq.iru.hifr.rt6req.pfxlen ) < 0
                && !( add && errno == EEXIST)   /* (already there) */
                && !(!add && errno == ESRCH))   /* (already gone)  */
            {
                // "%s: ioctl error doing %s on %s: %d %s; ... ignoring and continuing"
                FWRMSG( stderr, HHC00166, "E", pszProgName, pOp, pIF, errno, strerror( errno ));
            }
            continue;
        }
#endif // defined( HERC_TUN_ROUTE6 )

#if defined( HERC_TUN_PROXY )
        case HERC_PROXYADD:
        case HERC_PROXYDEL:
        {
            /* A proxy ARP or NDP entry, via netlink (no answer) */
            int add = (ctlreq.iCtlOp == HERC_PROXYADD);
            int af  = ctlreq.iru.hifr.proxyreq.af;

            pOp = af == AF_INET6 ? (add ? "RTM_NEWNEIGH proxy inet6" : "RTM_DELNEIGH proxy inet6")
                                 : (add ? "RTM_NEWNEIGH proxy inet"  : "RTM_DELNEIGH proxy inet");
            pIF = ctlreq.iru.hifr.proxyreq.ifname;
            ctlreq.iru.hifr.proxyreq.ifname[ IFNAMSIZ-1 ] = 0;

            if (MLVL( DEBUG ))
            {
                // "%s: Doing %s on %s ..."
                FWRMSG( stderr, HHC00167, "D", pszProgName, pOp, pIF );
            }
            if ((af == AF_INET || af == AF_INET6)
                ? tun_proxy( add, pIF, af, ctlreq.iru.hifr.proxyreq.addr ) < 0
                : (errno = EAFNOSUPPORT, 1))
            {
                if (!(!add && errno == ENOENT))     /* (already gone) */
                {
                    // "%s: ioctl error doing %s on %s: %d %s; ... ignoring and continuing"
                    FWRMSG( stderr, HHC00166, "E", pszProgName, pOp, pIF, errno, strerror( errno ));
                }
            }
            continue;
        }
#endif // defined( HERC_TUN_PROXY )

#endif // defined( HAVE_NET_IF_UTUN_H )

        case SIOCSIFADDR:
            pOp  = "SIOCSIFADDR";

#if defined(ENABLE_IPV6)
            if( ctlreq.iru.hifr.hifr_afamily == AF_INET6 )
            {
                pArg = &ctlreq.iru.hifr.in6_ifreq;
                fd = fd_inet6;
            }
            else
#endif /* defined(ENABLE_IPV6) */

            {
                pArg = &ctlreq.iru.hifr.ifreq;
            }
            pIF  = ctlreq.iru.hifr.hifr_name;
            break;

        case SIOCSIFDSTADDR:
            pOp  = "SIOCSIFDSTADDR";
            pArg = &ctlreq.iru.hifr.ifreq;
            pIF  = ctlreq.iru.hifr.hifr_name;
            break;

        case SIOCSIFFLAGS:
            pOp  = "SIOCSIFFLAGS";
            pArg = &ctlreq.iru.hifr.ifreq;
            pIF  = ctlreq.iru.hifr.hifr_name;
            break;

#if 0 /* (hercifc can't "get" information, only "set" it) */
        case SIOCGIFFLAGS:
            pOp  = "SIOCGIFFLAGS";
            pArg = &ctlreq.iru.hifr.ifreq;
            pIF  = ctlreq.iru.hifr.hifr_name;
            answer = 1;
            break;
#endif /* (caller should do 'ioctl' directly themselves instead) */

        case SIOCSIFMTU:
            pOp  = "SIOCSIFMTU";
            pArg = &ctlreq.iru.hifr.ifreq;
            pIF  = ctlreq.iru.hifr.hifr_name;
            break;

        case SIOCADDMULTI:
            pOp  = "SIOCADDMULTI";
            pArg = &ctlreq.iru.hifr.ifreq;
            pIF  = ctlreq.iru.hifr.hifr_name;
            break;

        case SIOCDELMULTI:
            pOp  = "SIOCDELMULTI";
            pArg = &ctlreq.iru.hifr.ifreq;
            pIF  = ctlreq.iru.hifr.hifr_name;
            break;

#ifdef OPTION_TUNTAP_SETNETMASK
        case SIOCSIFNETMASK:
            pOp  = "SIOCSIFNETMASK";
            pArg = &ctlreq.iru.hifr.ifreq;
            pIF  = ctlreq.iru.hifr.hifr_name;
            break;
#endif
#ifdef OPTION_TUNTAP_SETMACADDR
        case SIOCSIFHWADDR:
            pOp  = "SIOCSIFHWADDR";
            pArg = &ctlreq.iru.hifr.ifreq;
            pIF  = ctlreq.iru.hifr.hifr_name;
            break;
#endif
#ifdef OPTION_TUNTAP_DELADD_ROUTES
        case SIOCADDRT:
            pOp  = "SIOCADDRT";
            pArg = &ctlreq.iru.rtentry;
            pIF  = ctlreq.szIFName;
            ctlreq.iru.rtentry.rt_dev = ctlreq.szIFName;
            break;

        case SIOCDELRT:
            pOp  = "SIOCDELRT";
            pArg = &ctlreq.iru.rtentry;
            pIF  = ctlreq.szIFName;
            ctlreq.iru.rtentry.rt_dev = ctlreq.szIFName;
            break;
#endif
#ifdef OPTION_TUNTAP_CLRIPADDR
        case SIOCDIFADDR:
            pOp  = "SIOCDIFADDR";
            pArg = &ctlreq.iru.hifr.ifreq;
            pIF  = ctlreq.iru.hifr.hifr_name;
            break;
#endif
        case CTLREQ_OP_DONE:
            // HHC00169 "%s: DONE! ... exiting"
            FWRMSG( stderr, HHC00169, "I", pszProgName );
            close( STDIN_FILENO  );
            close( STDOUT_FILENO );
            close( STDERR_FILENO );
            exit( 0 );

        default:
            // "%s: Unknown request: %lX; ... ignoring and continuing"
            FWRMSG( stderr, HHC00165, "W", pszProgName, ctlreq.iCtlOp );
            continue;
        }

        if (MLVL( DEBUG ))
        {
            // "%s: Doing %s on %s ..."
            FWRMSG( stderr, HHC00167, "D", pszProgName, pOp, pIF );
        }

        rc = ioctl( fd, ctlreq.iCtlOp, pArg );
        if( rc < 0 )
        {
            if (1
        #if defined(SIOCSIFHWADDR) && defined(ENOTSUP)
                 /* Suppress spurious error message */
             && !(ctlreq.iCtlOp == SIOCSIFHWADDR && errno == ENOTSUP)
        #endif
        #if defined(SIOCDIFADDR) && defined(EINVAL)
                 /* Suppress spurious error message */
             && !(ctlreq.iCtlOp == SIOCDIFADDR   && errno == EINVAL)
        #endif
        #if defined(TUNSETIFF) && defined(EINVAL)
                 /* Suppress spurious error message */
             && !(ctlreq.iCtlOp == TUNSETIFF   && errno == EINVAL)
        #endif
        #if defined( HAVE_NET_IF_UTUN_H )
                 /* Suppress spurious error message */
             && !(ctlreq.iCtlOp == TUNSETIFF)
        #endif // defined( HAVE_NET_IF_UTUN_H )
               )
            {
                // "%s: ioctl error doing %s on %s: %d %s; ... ignoring and continuing"
                FWRMSG( stderr, HHC00166, "E", pszProgName, pOp, pIF, errno, strerror( errno ));
            }
        }
        else if (answer)
        {
//          VERIFY(0 <= write( STDOUT_FILENO, &ctlreq, CTLREQ_SIZE ));      /* Replaced by PJJ 04-Aug-2026 */
            VERIFY(0 <= write( STDIN_FILENO, &ctlreq, CTLREQ_SIZE ));
        }

    } // end while (1)

    UNREACHABLE_CODE( return -1 );
}

#endif // defined(BUILD_HERCIFC)

