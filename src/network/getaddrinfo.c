/*****************************************************************************
 * getaddrinfo.c: getaddrinfo/getnameinfo replacement functions
 *****************************************************************************
 * Copyright (C) 2005 VLC authors and VideoLAN
 * Copyright (C) 2002-2007 Rémi Denis-Courmont
 * $Id$
 *
 * Author: Rémi Denis-Courmont
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation; either version 2.1 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with this program; if not, write to the Free Software Foundation,
 * Inc., 51 Franklin Street, Fifth Floor, Boston MA 02110-1301, USA.
 *****************************************************************************/

#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <vlc_common.h>

#include <stddef.h> /* size_t */
#include <string.h> /* strlen(), memcpy(), memset(), strchr() */
#include <stdlib.h> /* malloc(), free(), strtoul() */
#include <errno.h>
#include <assert.h>

#include <sys/types.h>
#include <vlc_network.h>

int vlc_getnameinfo( const struct sockaddr *sa, int salen,
                     char *host, int hostlen, int *portnum, int flags )
{
    char psz_servbuf[6], *psz_serv;
    int i_servlen, i_val;

    flags |= NI_NUMERICSERV;
    if( portnum != NULL )
    {
        psz_serv = psz_servbuf;
        i_servlen = sizeof( psz_servbuf );
    }
    else
    {
        psz_serv = NULL;
        i_servlen = 0;
    }

    i_val = getnameinfo(sa, salen, host, hostlen, psz_serv, i_servlen, flags);

    if( portnum != NULL )
        *portnum = atoi( psz_serv );

    return i_val;
}


/**
 * Resolves a host name to a list of socket addresses (like getaddrinfo()).
 *
 * @param node host name to resolve (encoded as UTF-8), or NULL
 * @param i_port port number for the socket addresses
 * @param p_hints parameters (see getaddrinfo() manual page)
 * @param res pointer set to the resulting chained list.
 * @return 0 on success, a getaddrinfo() error otherwise.
 * On failure, *res is undefined. On success, it must be freed with
 * freeaddrinfo().
 */
int vlc_getaddrinfo (const char *node, unsigned port,
                     const struct addrinfo *hints, struct addrinfo **res)
{
    char hostbuf[NI_MAXHOST], portbuf[6], *servname;

    /*
     * In VLC, we always use port number as integer rather than strings
     * for historical reasons (and portability).
     */
    if (port != 0)
    {
        if (port > 65535)
            return EAI_SERVICE;
        /* cannot overflow */
        snprintf (portbuf, sizeof (portbuf), "%u", port);
        servname = portbuf;
    }
    else
        servname = NULL;

    /*
     * VLC extensions :
     * - accept the empty string as unspecified host (i.e. NULL)
     * - ignore square brackets (for IPv6 numerals)
     */
    if (node != NULL)
    {
        if (node[0] == '[')
        {
            size_t len = strlen (node + 1);
            if ((len <= sizeof (hostbuf)) && (node[len] == ']'))
            {
                assert (len > 0);
                memcpy (hostbuf, node + 1, len - 1);
                hostbuf[len - 1] = '\0';
                node = hostbuf;
            }
        }
        if (node[0] == '\0')
            node = NULL;
    }

    return getaddrinfo (node, servname, hints, res);
}

#if defined (_WIN32)
# include <vlc_atomic.h>
# include <vlc_interrupt.h>
# include "libvlc.h"

/* Windows cannot interrupt getaddrinfo(). It runs on a detached thread that
 * owns copies of its inputs and touches nothing else, so an interrupted
 * caller returns at once; whichever side ends last frees the request.
 * shortcut: the thread runs code of this library, so a program that unloads
 * libvlc while a lookup is still out may crash; switch to GetAddrInfoExW with
 * GetAddrInfoExCancel (Windows 8 and later) if LibVLC is embedded that way. */
struct vlc_gai_req
{
    atomic_uint refs;
    vlc_sem_t done;
    struct addrinfo hints, *result;
    bool has_hints, has_node;
    unsigned port;
    int error;
    char node[];
};

static void vlc_gai_release(struct vlc_gai_req *req)
{
    if (atomic_fetch_sub(&req->refs, 1) != 1)
        return;
    if (req->result != NULL)
        freeaddrinfo(req->result); /* the caller gave up on it */
    vlc_sem_destroy(&req->done);
    free(req);
}

static void *vlc_gai_thread(void *data)
{
    struct vlc_gai_req *req = data;

    req->error = vlc_getaddrinfo(req->has_node ? req->node : NULL, req->port,
                                 req->has_hints ? &req->hints : NULL,
                                 &req->result);
    if (req->error != 0)
        req->result = NULL;
    vlc_sem_post(&req->done);
    vlc_gai_release(req);
    return NULL;
}

int vlc_getaddrinfo_i11e(const char *node, unsigned port,
                         const struct addrinfo *hints, struct addrinfo **res)
{
    /* an interruption wakes one wait only: a killed caller (say, trying the
     * next access module) must not start another lookup */
    if (vlc_killed())
        return EAI_AGAIN;

    size_t len = node != NULL ? strlen(node) + 1 : 1;
    struct vlc_gai_req *req = malloc(sizeof (*req) + len);
    if (req == NULL)
        return EAI_MEMORY;

    atomic_init(&req->refs, 2);
    vlc_sem_init(&req->done, 0);
    req->has_node = node != NULL;
    memcpy(req->node, node != NULL ? node : "", len);
    req->has_hints = hints != NULL;
    if (hints != NULL)
    {   /* only the flags, family, socket type and protocol are inputs */
        req->hints = *hints;
        req->hints.ai_addrlen = 0;
        req->hints.ai_canonname = NULL;
        req->hints.ai_addr = NULL;
        req->hints.ai_next = NULL;
    }
    req->result = NULL;
    req->port = port;
    req->error = EAI_AGAIN;

    if (vlc_clone_detach(NULL, vlc_gai_thread, req, VLC_THREAD_PRIORITY_LOW))
    {
        vlc_sem_destroy(&req->done);
        free(req);
        return EAI_AGAIN;
    }

    int val = EAI_AGAIN;
    if (vlc_sem_wait_i11e(&req->done) == 0)
    {   /* posted by the thread, after it set the error and result */
        val = req->error;
        *res = req->result;
        req->result = NULL;
    }
    vlc_gai_release(req);
    return val;
}
#elif defined (__OS2__) \
 || defined (__ANDROID__) || defined (__APPLE__) \
 || defined (__native_client__)
#warning vlc_getaddr_info_i11e() not implemented!
int vlc_getaddrinfo_i11e(const char *node, unsigned port,
                         const struct addrinfo *hints, struct addrinfo **res)
{
    return vlc_getaddrinfo(node, port, hints, res);
}
#endif
