/*
 * A TLS 1.3 client (RFC 8446) with one of each: X25519,
 * TLS_CHACHA20_POLY1305_SHA256.  THE SERVER IS NOT AUTHENTICATED: its
 * certificate and signature are read, hashed and ignored.  One connection
 * at a time.
 *
 * tls_start() makes the key pair, before there is a connection whose
 * server is waiting; tls_handshake() does the rest over fd, whose name is
 * sent if it is not an address.  tls_read() gives what has arrived in a
 * buffer of its own: its length, 0 when the server has closed properly,
 * -1 on error.  The others return 0 or -1.  After -1, tls_error says why.
 *
 * What it calls, which the program provides: random_bytes(), and
 * io_read() and io_write(), which move exactly n bytes or return -1, with
 * io_error saying why (io_read() returns -2 for an end of file).
 */
extern	char	*tls_error, *io_error;

int	tls_start(), tls_handshake(), tls_read(), tls_write(), tls_close();
int	random_bytes(), io_read(), io_write();
