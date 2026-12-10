# The 286's userland: the headers (/usr/include), libc, and 2.11BSD's
# programs, built with the port's own compiler, assembler and linker
# (../cc/cc286) as 0411 executables, and the proto file that
# tools/mkfs211.py makes the root file system from.
#
#	make			everything: build/root is the tree, proto.build
#				the proto
#	make libc		build/lib/libc.a and crt0.o
#
# Upstream's sources are used as they are where they are: ../include,
# ../lib/libc, ../bin, ../sbin, ../ucb, ../usr.bin, ../libexec, ../etc.
# What the 286 adds or replaces is in ../lib/libc/i286.

# No built-in rules: with them, a stale host tool in DRIVER would be
# "made" here, with the 286's compiler.
MAKEFLAGS += -r
# macOS's make 3.81 takes that too late; cancelling the rules does it.
.SUFFIXES:
%: %.c
%: %.o

ROOT = ..
TOP = $(abspath $(ROOT))
B = build
# Everything is rebuilt when the compiler or any header changes.
DRIVER = $(ROOT)/cc/cc286 $(ROOT)/cc/cpp/cpp $(ROOT)/cc/c0/c0 \
	$(ROOT)/cc/c1/c1 $(ROOT)/cc/as/as $(ROOT)/cc/ld/ld
CC = LIB286=$(abspath $(B)) $(TOP)/cc/cc286
AS = $(ROOT)/cc/as/as
AR = ar
INC = $(B)/include
LIBC = $(B)/lib/libc.a
CRT0 = $(B)/lib/crt0.o
R = $(B)/root
L = $(ROOT)/lib/libc
M = $(L)/i286

all: libc programs proto.build

# ------------------------------------------------------------ /usr/include

# As upstream's include/Makefile installs it: sys, net and netinet are the
# kernel's headers, machine the 286's, and errno.h, signal.h and syslog.h
# are sys's.
$(INC)/.made: Makefile $(wildcard $(ROOT)/include/*.h $(ROOT)/sys/h/*.h \
		$(ROOT)/sys/ia16/*.h $(ROOT)/sys/net/*.h $(ROOT)/sys/netinet/*.h)
	@mkdir -p $(INC)
	@for f in $(abspath $(wildcard $(ROOT)/include/*.h)); do \
		ln -sfn $$f $(INC)/; done
	@for d in arpa protocols OLD; do \
		ln -sfn $(TOP)/include/$$d $(INC)/$$d; done
	@for f in errno.h signal.h syslog.h; do \
		ln -sfn sys/$$f $(INC)/$$f; done
	@rm -f $(INC)/sys $(INC)/machine $(INC)/net $(INC)/netinet
	@ln -s $(TOP)/sys/net $(INC)/net
	@ln -s $(TOP)/sys/netinet $(INC)/netinet
	@ln -s $(TOP)/sys/h $(INC)/sys
	@ln -s $(TOP)/sys/ia16 $(INC)/machine
	@touch $@

# ------------------------------------------------------------------- libc

# Upstream's C, from the lists in each directory's Makefile; gen's C
# versions of what the PDP-11 had in assembly (the VAX's list); and
# pdp/gen's two C files.
GEN = abort alarm atoi atol calloc closedir crypt ctime ctype_ daemon \
	devname disklabel err execvp fstab gcvt getenv getgrent \
	getgrgid getgrnam getlogin getgrouplist gethostname getpagesize \
	getpass getpwent getloadavg getmntinfo getttyent getttynam nlist \
	getusershell getwd initgroups isatty malloc mktemp ndbm opendir \
	perror popen psignal qsort random readdir regex scandir seekdir \
	setmode sethostname setenv siglist signal siginterrupt sigsetops \
	sleep strcasecmp strftime swab sysctl syslog system syserrlst \
	telldir time timezone ttyname ttyslot ualarm usleep valloc strdup \
	uname wait wait3 waitpid \
	abs bcmp bcopy bzero fabs ffs frexp index insque remque rindex \
	strcat strcmp strcpy strlen strncat strncmp strncpy
PDPGEN = atof ecvt
STDIO = clrerr doscan exit fdopen filbuf findiop flsbuf fopen fprintf \
	fread freopen fseek ftell fwrite getchar getw printf putchar putw \
	rew scanf setbuf setbuffer setvbuf sprintf strout ungetc vfprintf \
	vprintf vsprintf fgetc fgets fputc fputs gets puts
STDLIB = getopt getsubopt strtol strtoul
STRING = strcspn strerror strpbrk strsep strspn strstr strtok
COMPAT41 = ftime gtty nice pause rand stty times utime
COMPAT43 = creat gethostid sethostid setregid setreuid setrgid setruid \
	sigcompat
COMPATSYS5 = memccpy memchr memcmp memcpy memset strchr strrchr tmpnam
# The networking's: inet, the name and service lookups, and the resolver,
# with host names from the name server and /etc/hosts (HOSTLOOKUP=named,
# as upstream's lib/libc/Makefile defaults).
INET = inet_addr inet_lnaof inet_maddr inet_netof inet_network inet_ntoa
NET = getnbyaddr getnbyname getnent getpent getpname getproto getsbyname \
	getsbyport getsent herror rcmd res_comp res_debug res_init \
	res_mkquery res_query res_send rexec ruserpass
NAMED = gethnamadr sethostent

# The 286's: the system call stubs, generated (mksys.sh) and written,
# setjmp, alloca, modf and ldexp, printf's engine, and the compiler's
# helpers.
SYSS = $(wildcard $(M)/sys/*.s)
MDS = $(M)/gen/setjmp.s $(M)/gen/alloca.s $(M)/net/byteorder.s
MDC = $(M)/gen/modf.c $(M)/gen/symtab286.c $(M)/stdio/doprnt.c

LO = $(B)/libc
COBJS = $(GEN:%=$(LO)/gen/%.o) $(PDPGEN:%=$(LO)/pdp/gen/%.o) \
	$(STDIO:%=$(LO)/stdio/%.o) $(STDLIB:%=$(LO)/stdlib/%.o) \
	$(STRING:%=$(LO)/string/%.o) $(COMPAT41:%=$(LO)/compat-4.1/%.o) \
	$(COMPAT43:%=$(LO)/compat-43/%.o) \
	$(COMPATSYS5:%=$(LO)/compat-sys5/%.o) \
	$(INET:%=$(LO)/inet/%.o) $(NET:%=$(LO)/net/%.o) \
	$(NAMED:%=$(LO)/net/named/%.o) $(MDC:$(M)/%.c=$(LO)/i286/%.o)
SOBJS = $(SYSS:$(M)/%.s=$(LO)/i286/%.o) $(MDS:$(M)/%.s=$(LO)/i286/%.o) \
	$(LO)/long.o $(LO)/float.o

libc: $(LIBC) $(CRT0) $(LIBS)

$(LO)/%.o: $(L)/%.c $(INC)/.made $(DRIVER)
	@mkdir -p $(dir $@)
	$(CC) -c -o $@ $<

$(LO)/i286/%.o: $(M)/%.s
	@mkdir -p $(dir $@)
	$(AS) -o $@ $<

$(LO)/gensys/.made: $(M)/sys/mksys.sh $(ROOT)/include/syscall.h
	@mkdir -p $(LO)/gensys
	sh $(M)/sys/mksys.sh $(ROOT)/include/syscall.h $(LO)/gensys
	@for f in $(LO)/gensys/*.s; do \
		$(AS) -o $${f%.s}.o $$f || exit 1; done
	@touch $@

$(LO)/long.o: $(ROOT)/cc/lib286/long.s
	@mkdir -p $(dir $@)
	$(AS) -o $@ $<

$(LO)/float.o: $(ROOT)/cc/lib286/float.s
	@mkdir -p $(dir $@)
	$(AS) -o $@ $<

$(LIBC): $(COBJS) $(SOBJS) $(LO)/gensys/.made
	@mkdir -p $(dir $@)
	rm -f $@
	$(AR) rcS $@ $(COBJS) $(SOBJS) $(LO)/gensys/*.o

# libutil, upstream's usr.lib/libutil: login(), logout(), logwtmp().
UTIL = login logout logwtmp dkcksum
LIBUTIL = $(B)/lib/libutil.a
UOBJS = $(UTIL:%=$(B)/libutil/%.o)

$(B)/libutil/%.o: $(ROOT)/usr.lib/libutil/%.c $(INC)/.made $(DRIVER)
	@mkdir -p $(dir $@)
	$(CC) -I$(ROOT)/usr.lib/libutil -c -o $@ $<

$(LIBUTIL): $(UOBJS)
	@mkdir -p $(dir $@)
	rm -f $@
	$(AR) rcS $@ $(UOBJS)

# liberrlst, upstream's usr.lib/liberrlst: sys_errlist[], which only
# mkerrlst links with; everything else reads /etc/syserrlst.
LIBERRLST = $(B)/lib/liberrlst.a

$(B)/liberrlst/errlst.o: $(ROOT)/usr.lib/liberrlst/errlst.c $(INC)/.made $(DRIVER)
	@mkdir -p $(dir $@)
	$(CC) -c -o $@ $<

$(LIBERRLST): $(B)/liberrlst/errlst.o
	@mkdir -p $(dir $@)
	rm -f $@
	$(AR) rcS $@ $(B)/liberrlst/errlst.o

# libtermcap and libcurses, upstream's usr.lib/libtermlib and libcurses,
# with their Makefiles' definitions.
TERMLIB = termcap tgoto tputs
LIBTERMCAP = $(B)/lib/libtermcap.a
TOBJS = $(TERMLIB:%=$(B)/libtermcap/%.o)

$(B)/libtermcap/%.o: $(ROOT)/usr.lib/libtermlib/%.c $(INC)/.made $(DRIVER)
	@mkdir -p $(dir $@)
	$(CC) -DNOSCCS -DCM_N -DCM_GT -DCM_B -DCM_D -c -o $@ $<

$(LIBTERMCAP): $(TOBJS)
	@mkdir -p $(dir $@)
	rm -f $@
	$(AR) rcS $@ $(TOBJS)

CURSES = addch addstr box clear clrtobot clrtoeol cr_put cr_tty curses \
	delch deleteln delwin endwin erase fullname getch getstr idlok \
	id_subwins initscr insch insertln longname move mvprintw mvscanw \
	mvwin newwin overlay overwrite printw putchar refresh scanw scroll \
	toucholap standout touchwin tstp unctrl
LIBCURSES = $(B)/lib/libcurses.a
CUOBJS = $(CURSES:%=$(B)/libcurses/%.o)

$(B)/libcurses/%.o: $(ROOT)/usr.lib/libcurses/%.c $(INC)/.made $(DRIVER)
	@mkdir -p $(dir $@)
	$(CC) -DNOSCCS -I$(ROOT)/usr.lib/libcurses -c -o $@ $<

$(LIBCURSES): $(CUOBJS)
	@mkdir -p $(dir $@)
	rm -f $@
	$(AR) rcS $@ $(CUOBJS)

# libm, which upstream's usr.lib makes a link to libom.
LIBOM = asin atan hypot jn j0 j1 pow gamma log sin sqrt tan tanh sinh \
	erf exp floor
LIBM = $(B)/lib/libm.a
MOBJS = $(LIBOM:%=$(B)/libom/%.o)

$(B)/libom/%.o: $(ROOT)/usr.lib/libom/%.c $(INC)/.made $(DRIVER)
	@mkdir -p $(dir $@)
	$(CC) -c -o $@ $<

$(LIBM): $(MOBJS)
	@mkdir -p $(dir $@)
	rm -f $@
	$(AR) rcS $@ $(MOBJS)

# The Fortran 77 math/startup, I/O and Unix libraries.  Version files are
# part of the upstream archives; mkvers/mkindx, the trace handler and the
# separate libI66 compatibility object are build helpers, not members.
F77LIBDIR = $(ROOT)/usr.lib/libF77
I77DIR = $(ROOT)/usr.lib/libI77
U77DIR = $(ROOT)/usr.lib/libU77
F77_SRCS = $(filter-out %/Usef.c %/mkindx.c %/mkvers.c %/trapov_.c, \
	$(wildcard $(F77LIBDIR)/*.c))
I77_SRCS = $(filter-out %/libI66.c %/mkindx.c %/mkvers.c, \
	$(wildcard $(I77DIR)/*.c))
U77_SRCS = $(filter-out %/mkindx.c %/mkvers.c,$(wildcard $(U77DIR)/*.c))
LIBF77 = $(B)/lib/libF77.a
LIBI77 = $(B)/lib/libI77.a
LIBU77 = $(B)/lib/libU77.a
F77_OBJS = $(patsubst $(F77LIBDIR)/%.c,$(B)/libF77/%.o,$(F77_SRCS))
I77_OBJS = $(patsubst $(I77DIR)/%.c,$(B)/libI77/%.o,$(I77_SRCS))
U77_OBJS = $(patsubst $(U77DIR)/%.c,$(B)/libU77/%.o,$(U77_SRCS))

$(B)/libF77/%.o: $(F77LIBDIR)/%.c $(INC)/.made $(DRIVER)
	@mkdir -p $(dir $@)
	cd $(F77LIBDIR) && $(CC) -w -I. -I$(abspath $(I77DIR)) -c \
		-o $(abspath $@) $(notdir $<)

$(B)/libI77/%.o: $(I77DIR)/%.c $(INC)/.made $(DRIVER)
	@mkdir -p $(dir $@)
	cd $(I77DIR) && $(CC) -w -I. -c -o $(abspath $@) $(notdir $<)

$(B)/libU77/%.o: $(U77DIR)/%.c $(INC)/.made $(DRIVER)
	@mkdir -p $(dir $@)
	cd $(U77DIR) && $(CC) -w -I. -I$(abspath $(I77DIR)) -c \
		-o $(abspath $@) $(notdir $<)

$(LIBF77): $(F77_OBJS)
	@mkdir -p $(dir $@)
	rm -f $@
	$(AR) rcS $@ $(F77_OBJS)

$(LIBI77): $(I77_OBJS)
	@mkdir -p $(dir $@)
	rm -f $@
	$(AR) rcS $@ $(I77_OBJS)

$(LIBU77): $(U77_OBJS)
	@mkdir -p $(dir $@)
	rm -f $@
	$(AR) rcS $@ $(U77_OBJS)

# libl, upstream's usr.lib/libln, which lex's scanners link with.  Its
# reject.c does not compile without a scanner's definitions and is left
# out; nothing here uses REJECT.
LIBL_SRCS = allprint main yyless yywrap
LIBL = $(B)/lib/libl.a
LOBJS = $(LIBL_SRCS:%=$(B)/libln/%.o)

$(B)/libln/%.o: $(ROOT)/usr.lib/libln/%.c $(INC)/.made $(DRIVER)
	@mkdir -p $(dir $@)
	$(CC) -c -o $@ $<

$(LIBL): $(LOBJS)
	@mkdir -p $(dir $@)
	rm -f $@
	$(AR) rcS $@ $(LOBJS)

# libtermlib, upstream's other name for libtermcap.
LIBTERMLIB = $(B)/lib/libtermlib.a
$(LIBTERMLIB): $(LIBTERMCAP)
	cp $< $@

# Every library a program may name with -l.
LIBS = $(LIBUTIL) $(LIBERRLST) $(LIBTERMCAP) $(LIBTERMLIB) $(LIBCURSES) \
	$(LIBM) $(LIBL) $(LIBF77) $(LIBI77) $(LIBU77)

$(CRT0): $(M)/csu/crt0.s
	@mkdir -p $(dir $@)
	$(AS) -o $@ $<

# --------------------------------------------------------------- programs

# Upstream's yacc, built for the host as cpp, c0 and c1 are, for the
# programs written in it; its parser skeleton is read where it is.
YACC = $(B)/host/yacc
YACCDIR = $(ROOT)/usr.bin/yacc
HOSTCC = cc
HOSTCFLAGS = -O2 -std=gnu89 -fwrapv -fsigned-char -w \
	-Wno-int-conversion -Wno-return-mismatch \
	-Wno-incompatible-pointer-types -Wno-implicit-function-declaration \
	-Wno-implicit-int

$(YACC): $(wildcard $(YACCDIR)/y?.c) $(YACCDIR)/dextern $(YACCDIR)/files
	@mkdir -p $(dir $@)
	$(HOSTCC) $(HOSTCFLAGS) -DPARSER='"$(abspath $(YACCDIR))/yaccpar"' \
		-o $@ $(wildcard $(YACCDIR)/y?.c)

# f77's grammar exceeds MEDIUM yacc's state storage.  The target yacc keeps
# its normal size; this host-only generator is used while cross-building.
F77YACC = $(B)/host/yacc-f77
$(F77YACC): $(wildcard $(YACCDIR)/y?.c) $(YACCDIR)/dextern $(YACCDIR)/files
	@mkdir -p $(dir $@)
	$(HOSTCC) $(HOSTCFLAGS) -DHUGE \
		-DPARSER='"$(abspath $(YACCDIR))/yaccpar"' \
		-o $@ $(wildcard $(YACCDIR)/y?.c)

F77CDIR = $(ROOT)/usr.bin/f77
F77GRAM = $(ROOT)/user/$(B)/gen/f77gram.c
$(F77GRAM): $(F77CDIR)/gram.head $(F77CDIR)/gram.dcl $(F77CDIR)/gram.expr \
		$(F77CDIR)/gram.exec $(F77CDIR)/gram.io $(F77CDIR)/tokdefs \
		$(F77YACC)
	@mkdir -p $(B)/gen/f77gram.d
	@{ sed 's/#define/%token/' $(F77CDIR)/tokdefs; \
		cat $(F77CDIR)/gram.head $(F77CDIR)/gram.dcl \
		$(F77CDIR)/gram.expr $(F77CDIR)/gram.exec \
		$(F77CDIR)/gram.io; } > $(B)/gen/f77gram.d/gram.in
	cd $(B)/gen/f77gram.d && $(abspath $(F77YACC)) gram.in
	mv $(B)/gen/f77gram.d/y.tab.c $@
	rm -f $(B)/gen/f77gram.d/gram.in $(B)/gen/f77gram.d/y.output
	rmdir $(B)/gen/f77gram.d

# make's grammar, whose yacc output stays beside it in gram.d.
$(ROOT)/user/$(B)/gen/gram.c: $(ROOT)/bin/make/gram.y $(YACC)
	@mkdir -p $(B)/gen/gram.d
	cd $(B)/gen/gram.d && $(abspath $(YACC)) $(abspath $<)
	mv $(B)/gen/gram.d/y.tab.c $@

$(ROOT)/user/$(B)/gen/%.c: $(ROOT)/bin/%.y $(YACC)
	@mkdir -p $(B)/gen/$*.tmp
	cd $(B)/gen/$*.tmp && $(abspath $(YACC)) $(abspath $<)
	mv $(B)/gen/$*.tmp/y.tab.c $@
	rmdir $(B)/gen/$*.tmp

# Upstream's lex, built for the host as yacc is; its drivers are read
# where they are.  Its grammar passes pointers through yacc's values.
LEX = $(B)/host/lex
LEXDIR = $(ROOT)/usr.bin/lex

$(B)/host/lex.d/y.tab.c: $(LEXDIR)/parser.y $(LEXDIR)/ldefs.c $(YACC)
	@mkdir -p $(dir $@)
	cd $(dir $@) && $(abspath $(YACC)) $(abspath $<)

$(LEX): $(wildcard $(LEXDIR)/*.c) $(B)/host/lex.d/y.tab.c
	@mkdir -p $(dir $@)
	$(HOSTCC) $(HOSTCFLAGS) -Dunix '-Dcfree(a,b,c)=0' -DYYSTYPE=long -fno-builtin \
		-I$(LEXDIR) \
		-DNCFORM='"$(abspath $(LEXDIR))/ncform"' \
		-DNRFORM='"$(abspath $(LEXDIR))/nrform"' \
		-o $@ $(LEXDIR)/lmain.c $(LEXDIR)/sub1.c $(LEXDIR)/sub2.c \
		$(LEXDIR)/header.c $(B)/host/lex.d/y.tab.c

# awk, as its Makefile makes it: the grammar's token numbers are awk.h,
# the scanner is lex's, and proc, run here on the host, writes the table
# of procedures. token.c, which upstream edits from awk.h, is as it was.
AWK = $(ROOT)/bin/awk
AG = $(B)/gen/awk.d
AWKGEN = $(ROOT)/user/$(B)/gen

$(AG)/awk.h: $(AWK)/awk.g.y $(YACC)
	@mkdir -p $(AG)
	cd $(AG) && $(abspath $(YACC)) -d $(abspath $<)
	cp $(AG)/y.tab.h $@

$(AWKGEN)/awk.g.c: $(AG)/awk.h
	cp $(AG)/y.tab.c $@

$(AWKGEN)/awk.lx.c: $(AWK)/awk.lx.l $(LEX) $(wildcard $(LEXDIR)/n?form)
	@mkdir -p $(B)/gen
	$(LEX) -t $< > $@.tmp
	mv $@.tmp $@

$(AG)/proc: $(AWK)/proc.c $(AWK)/token.c $(AG)/awk.h
	$(HOSTCC) $(HOSTCFLAGS) -I$(AG) -I$(AWK) -o $@ $(AWK)/proc.c \
		$(AWK)/token.c

$(AWKGEN)/proctab.c: $(AG)/proc
	$(AG)/proc > $@.tmp
	mv $@.tmp $@

# ftpd's grammar.
$(ROOT)/user/$(B)/gen/ftpcmd.c: $(ROOT)/libexec/ftpd/ftpcmd.y $(YACC)
	@mkdir -p $(B)/gen/ftpcmd.d
	cd $(B)/gen/ftpcmd.d && $(abspath $(YACC)) $(abspath $<)
	mv $(B)/gen/ftpcmd.d/y.tab.c $@

# cpp's grammar, for the cpp that runs on the 286.
$(ROOT)/user/$(B)/gen/cpy.c: $(ROOT)/cc/cpp/cpy.y $(YACC)
	@mkdir -p $(B)/gen/cpy.d
	cd $(B)/gen/cpy.d && $(abspath $(YACC)) $(abspath $<)
	mv $(B)/gen/cpy.d/y.tab.c $@

# egrep's grammar.
$(ROOT)/user/$(B)/gen/egrep.c: $(ROOT)/usr.bin/egrep.y $(YACC)
	@mkdir -p $(B)/gen/egrep.d
	cd $(B)/gen/egrep.d && $(abspath $(YACC)) $(abspath $<)
	mv $(B)/gen/egrep.d/y.tab.c $@

# lex's grammar, for the lex that runs on the 286.
$(ROOT)/user/$(B)/gen/lexgram.c: $(LEXDIR)/parser.y $(YACC)
	@mkdir -p $(B)/gen/lexgram.d
	cd $(B)/gen/lexgram.d && $(abspath $(YACC)) $(abspath $<)
	mv $(B)/gen/lexgram.d/y.tab.c $@

# ex (vi), as its Makefile makes it: mkstr, built for the host, takes the
# error messages out of the sources into exstrings, which ex reads, and
# leaves their places there in the copies that are compiled.
MKSTR = $(B)/host/mkstr
$(MKSTR): $(ROOT)/ucb/mkstr.c
	@mkdir -p $(dir $@)
	$(HOSTCC) $(HOSTCFLAGS) -o $@ $<

EXSRC = ex ex_addr ex_cmds ex_cmds2 ex_cmdsub ex_data ex_extern \
	ex_get ex_io ex_put ex_re ex_set ex_subr ex_tagio \
	ex_temp ex_tty ex_unix ex_v ex_vadj ex_vget ex_vmain \
	ex_voper ex_vops ex_vops2 ex_vops3 ex_vput ex_vwind printf
EXGEN = $(ROOT)/user/$(B)/gen/ex
$(EXGEN)/.made: $(MKSTR) $(EXSRC:%=$(ROOT)/ucb/ex/%.c)
	@mkdir -p $(B)/gen/ex/x
	cd $(B)/gen/ex && for f in $(EXSRC); do \
		ln -sf $(TOP)/ucb/ex/$$f.c $$f.c; done
	cd $(B)/gen/ex && \
		$(abspath $(MKSTR)) exstrings x/ $(EXSRC:%=%.c)
	@touch $@

$(EXSRC:%=$(EXGEN)/x/%.c): $(EXGEN)/.made ;

# Each program is NAME:DIR:SOURCES[:LIBS], installed at DIR/NAME on the
# root; SOURCES are relative to the top of the tree, LIBS are -lname.
PROGS = \
	cat:bin:bin/cat.c echo:bin:bin/echo.c cp:bin:bin/cp.c \
	mv:bin:bin/mv.c rm:bin:bin/rm.c ln:bin:bin/ln.c \
	mkdir:bin:bin/mkdir.c rmdir:bin:bin/rmdir.c pwd:bin:bin/pwd.c \
	chmod:bin:bin/chmod.c chgrp:bin:bin/chgrp.c date:bin:bin/date.c \
	sync:bin:bin/sync.c kill:bin:bin/kill.c ed:bin:bin/ed.c \
	grep:bin:bin/grep.c od:bin:bin/od.c df:bin:bin/df.c \
	du:bin:bin/du.c dd:bin:bin/dd.c cmp:bin:bin/cmp.c tee:bin:bin/tee.c \
	time:bin:bin/time.c pr:bin:bin/pr.c who:bin:bin/who.c \
	nice:bin:bin/nice.c tar:bin:bin/tar.c pagesize:bin:bin/pagesize.c \
	expr:bin:user/build/gen/expr.c \
	hostname:bin:bin/hostname/hostname.c \
	ls:bin:bin/ls/ls.c,bin/ls/stat_flags.c \
	test:bin:bin/test/test.c,bin/test/operators.c \
	stty:bin:bin/stty/stty.c \
	sed:bin:bin/sed/sed0.c,bin/sed/sed1.c \
	login:bin:bin/login/login.c:-lutil \
	passwd:bin:bin/passwd/passwd.c su:bin:bin/su.c \
	chpass:bin:bin/chpass/chpass.c,bin/chpass/field.c,bin/chpass/util.c \
	vipw:usr/sbin:usr.sbin/vipw/vipw.c \
	sh:bin:bin/sh/args.c,bin/sh/blok.c,bin/sh/builtin.c,bin/sh/cmd.c,bin/sh/ctype.c,bin/sh/error.c,bin/sh/expand.c,bin/sh/fault.c,bin/sh/io.c,bin/sh/macro.c,bin/sh/main.c,bin/sh/msg.c,bin/sh/name.c,bin/sh/print.c,bin/sh/service.c,bin/sh/setbrk.c,bin/sh/stak.c,bin/sh/string.c,bin/sh/word.c,bin/sh/xec.c \
	init:sbin:sbin/init/init.c reboot:sbin:sbin/reboot/reboot.c \
	mknod:sbin:sbin/mknod/mknod.c mkpasswd:sbin:sbin/mkpasswd/mkpasswd.c \
	mount:sbin:sbin/mount/mount.c,sbin/mount/getmntopts.c,sbin/mount/mount_ufs.c \
	umount:sbin:sbin/umount/umount.c \
	fsck:sbin:sbin/fsck/dir.c,sbin/fsck/inode.c,sbin/fsck/main.c,sbin/fsck/pass1.c,sbin/fsck/pass1b.c,sbin/fsck/pass2.c,sbin/fsck/pass3.c,sbin/fsck/pass4.c,sbin/fsck/pass5.c,sbin/fsck/setup.c,sbin/fsck/utilities.c \
	update:usr/sbin:usr.sbin/update/update.c \
	head:usr/ucb:ucb/head.c tail:usr/ucb:ucb/tail.c wc:usr/ucb:ucb/wc.c \
	printenv:usr/ucb:ucb/printenv.c yes:usr/ucb:ucb/yes.c \
	more:usr/ucb:ucb/more/more.c:-ltermcap \
	cursestest:bin:user/cursestest.c:-lcurses,-ltermcap \
	strings:usr/ucb:ucb/strings.c expand:usr/ucb:ucb/expand.c \
	unexpand:usr/ucb:ucb/unexpand.c fold:usr/ucb:ucb/fold.c \
	basename:usr/bin:usr.bin/basename.c cal:usr/bin:usr.bin/cal.c \
	comm:usr/bin:usr.bin/comm.c rev:usr/bin:usr.bin/rev.c \
	sleep:usr/bin:usr.bin/sleep.c sort:usr/bin:usr.bin/sort.c \
	split:usr/bin:usr.bin/split.c sum:usr/bin:usr.bin/sum.c \
	touch:usr/bin:usr.bin/touch.c tr:usr/bin:usr.bin/tr.c \
	tty:usr/bin:usr.bin/tty.c uniq:usr/bin:usr.bin/uniq.c \
	tsort:usr/bin:usr.bin/tsort.c look:usr/bin:usr.bin/look.c \
	find:usr/bin:usr.bin/find/find.c xargs:usr/bin:usr.bin/xargs/xargs.c \
	bigram:usr/libexec/find:usr.bin/find/bigram.c \
	code:usr/libexec/find:usr.bin/find/code.c \
	printf:usr/bin:usr.bin/printf/printf.c \
	uname:usr/bin:usr.bin/uname/uname.c id:usr/bin:usr.bin/id/id.c \
	mkerrlst:usr/bin:usr.bin/mkerrlst/mkerrlst.c:-lerrlst \
	getty:usr/libexec:libexec/getty/main.c,libexec/getty/init.c,libexec/getty/subr.c,libexec/getty/gettytab.c,libexec/getty/get_date.c \
	diff:bin:bin/diff/diff.c,bin/diff/diffdir.c,bin/diff/diffreg.c \
	diffh:usr/libexec:bin/diff/diffh.c \
	make:bin:bin/make/ident.c,bin/make/main.c,bin/make/doname.c,bin/make/misc.c,bin/make/files.c,bin/make/dosys.c,user/build/gen/gram.c \
	ar:bin:bin/ar/append.c,bin/ar/ar.c,bin/ar/archive.c,bin/ar/contents.c,bin/ar/delete.c,bin/ar/extract.c,bin/ar/misc.c,bin/ar/move.c,bin/ar/print.c,bin/ar/replace.c,bin/ar/strmode.c \
	disklabel:sbin:bin/disklabel/disklabel.c:-lutil \
	newfs:sbin:sbin/newfs/newfs.c mkfs:sbin:sbin/mkfs/mkfs.c \
	awk:bin:user/build/gen/awk.g.c,user/build/gen/awk.lx.c,bin/awk/b.c,bin/awk/main.c,bin/awk/token.c,bin/awk/tran.c,bin/awk/lib.c,bin/awk/run.c,bin/awk/parse.c,user/build/gen/proctab.c,bin/awk/freeze.c:-lm \
	f77:usr/bin:usr.bin/f77/driver.c,usr.bin/f77/pdp11x.c \
	f77pass1:usr/libexec:usr.bin/f77/data.c,usr.bin/f77/equiv.c,usr.bin/f77/error.c,usr.bin/f77/exec.c,usr.bin/f77/expr.c,user/build/gen/f77gram.c,usr.bin/f77/init.c,usr.bin/f77/intr.c,usr.bin/f77/io.c,usr.bin/f77/lex.c,usr.bin/f77/main.c,usr.bin/f77/misc.c,usr.bin/f77/pdp11.c,usr.bin/f77/pdp11x.c,usr.bin/f77/proc.c,usr.bin/f77/put.c,usr.bin/f77/putdmr.c \
	cpp:lib:cc/cpp/cpp.c,user/build/gen/cpy.c \
	c0:lib:cc/c0/c00.c,cc/c0/c01.c,cc/c0/c02.c,cc/c0/c03.c,cc/c0/c04.c,cc/c0/c05.c \
	c1:lib:cc/c1/c10.c,cc/c1/c11.c,cc/c1/c12.c,cc/c1/c13.c,cc/c1/table.c \
	cc:bin:bin/cc.c \
	ld:bin:cc/ld/ld.c \
	as:bin:cc/as/as.c,cc/as/ins.c,cc/as/obj.c \
	strip:bin:bin/strip.c size:bin:bin/size.c nm:bin:bin/nm/nm.c \
	ranlib:usr/bin:bin/ar/archive.c,usr.bin/ranlib/build.c,usr.bin/ranlib/misc.c,usr.bin/ranlib/ranlib.c,usr.bin/ranlib/touch.c \
	install:usr/bin:usr.bin/xinstall/xinstall.c,bin/ls/stat_flags.c \
	xstr:usr/ucb:ucb/xstr.c mkstr:usr/ucb:ucb/mkstr.c \
	ctags:usr/ucb:ucb/ctags.c unifdef:usr/ucb:ucb/unifdef.c \
	chown:usr/sbin:usr.sbin/chown/chown.c \
	m4:usr/bin:usr.bin/m4/eval.c,usr.bin/m4/expr.c,usr.bin/m4/look.c,usr.bin/m4/main.c,usr.bin/m4/misc.c \
	join:usr/bin:usr.bin/join.c fgrep:usr/bin:usr.bin/fgrep.c egrep:usr/bin:user/build/gen/egrep.c \
	yacc:usr/bin:usr.bin/yacc/y1.c,usr.bin/yacc/y2.c,usr.bin/yacc/y3.c,usr.bin/yacc/y4.c \
	lex:usr/bin:usr.bin/lex/lmain.c,user/build/gen/lexgram.c,usr.bin/lex/sub1.c,usr.bin/lex/sub2.c,usr.bin/lex/header.c \
	ps:bin:bin/ps.c w:usr/ucb:ucb/w.c dmesg:sbin:sbin/dmesg/dmesg.c \
	hello:bin:user/hello.c systest:bin:user/systest.c \
	ifconfig:sbin:sbin/ifconfig/ifconfig.c route:sbin:sbin/route/route.c \
	ping:bin:bin/ping/ping.c rcp:bin:bin/rcp.c \
	netstat:usr/ucb:ucb/netstat/inet.c,ucb/netstat/if.c,ucb/netstat/main.c,ucb/netstat/mbuf.c,ucb/netstat/route.c,ucb/netstat/unix.c \
	arp:usr/sbin:usr.sbin/arp/arp.c trpt:usr/sbin:usr.sbin/trpt/trpt.c \
	telnet:usr/ucb:ucb/telnet.c rlogin:usr/ucb:ucb/rlogin.c \
	rsh:usr/ucb:ucb/rsh.c \
	ftp:usr/ucb:ucb/ftp/cmds.c,ucb/ftp/cmdtab.c,ucb/ftp/ftp.c,ucb/ftp/glob.c,ucb/ftp/main.c,ucb/ftp/ruserpass.c,ucb/ftp/domacro.c \
	inetd:usr/sbin:usr.sbin/inetd/inetd.c \
	telnetd:usr/libexec:libexec/telnetd/telnetd.c \
	rlogind:usr/libexec:libexec/rlogind/rlogind.c:-lutil \
	rshd:usr/libexec:libexec/rshd/rshd.c \
	ftpd:usr/libexec:libexec/ftpd/ftpd.c,user/build/gen/ftpcmd.c,libexec/ftpd/glob.c,libexec/ftpd/logwtmp.c,libexec/ftpd/popen.c,libexec/ftpd/vers.c \
	nettest:bin:user/nettest.c \
	syslogd:usr/sbin:usr.sbin/syslogd/syslogd.c \
	logger:usr/ucb:ucb/logger.c mail:bin:bin/mail.c \
	biff:usr/ucb:ucb/biff.c from:usr/ucb:ucb/from.c \
	comsat:usr/libexec:libexec/comsat/comsat.c \
	finger:usr/ucb:ucb/finger/finger.c,ucb/finger/lprint.c,ucb/finger/net.c,ucb/finger/sprint.c,ucb/finger/util.c \
	fingerd:usr/libexec:libexec/fingerd/fingerd.c \
	whois:usr/ucb:ucb/whois.c \
	tftp:usr/ucb:ucb/tftp/main.c,ucb/tftp/tftp.c,ucb/tftp/tftpsubs.c \
	tftpd:usr/libexec:libexec/tftpd/tftpd.c,libexec/tftpd/tftpsubs.c \
	rexecd:usr/libexec:libexec/rexecd/rexecd.c \
	ntalkd:usr/libexec:libexec/talkd/announce.c,libexec/talkd/print.c,libexec/talkd/process.c,libexec/talkd/table.c,libexec/talkd/talkd.c \
	talk:usr/ucb:ucb/talk/talk.c,ucb/talk/get_names.c,ucb/talk/display.c,ucb/talk/io.c,ucb/talk/ctl.c,ucb/talk/init_disp.c,ucb/talk/msgs.c,ucb/talk/get_addrs.c,ucb/talk/ctl_transact.c,ucb/talk/invite.c,ucb/talk/look_up.c:-lcurses,-ltermcap \
	rwho:usr/ucb:ucb/rwho.c ruptime:usr/ucb:ucb/ruptime.c \
	rwhod:usr/sbin:usr.sbin/rwhod/rwhod.c \
	traceroute:usr/sbin:usr.sbin/traceroute/traceroute.c \
	fetch:usr/bin:usr.bin/fetch/fetch.c,usr.bin/fetch/tls.c,usr.bin/fetch/random.c,usr.bin/fetch/sha256.c,usr.bin/fetch/chapoly.c,usr.bin/fetch/x25519.c \
	unzip:usr/bin:usr.bin/unzip/unzip.c,usr.bin/unzip/inflate.c \
	dpak:usr/bin:usr.bin/dpak/main.c,usr.bin/dpak/client.c,usr.bin/dpak/net.c,usr.bin/dpak/crypto.c,usr.bin/dpak/self.c,usr.bin/dpak/remove.c:-ltermcap \
	pdpfetch:usr/bin:usr.bin/pdpfetch/pdpfetch.c \
	httpd:usr/sbin:usr.sbin/httpd/httpd.c \
	hunt:usr/games:games/hunt/hunt.c,games/hunt/connect.c,games/hunt/playit.c,games/hunt/pathname.c:-lcurses,-ltermcap \
	hunt.driver:usr/games/lib:games/hunt/answer.c,games/hunt/driver.c,games/hunt/draw.c,games/hunt/execute.c,games/hunt/expl.c,games/hunt/makemaze.c,games/hunt/shots.c,games/hunt/terminal.c,games/hunt/extern.c,games/hunt/pathname.c:-lcurses,-ltermcap \
	ex:usr/ucb:user/build/gen/ex/x/ex.c,user/build/gen/ex/x/ex_addr.c,user/build/gen/ex/x/ex_cmds.c,user/build/gen/ex/x/ex_cmds2.c,user/build/gen/ex/x/ex_cmdsub.c,user/build/gen/ex/x/ex_data.c,user/build/gen/ex/x/ex_extern.c,user/build/gen/ex/x/ex_get.c,user/build/gen/ex/x/ex_io.c,user/build/gen/ex/x/ex_put.c,user/build/gen/ex/x/ex_re.c,user/build/gen/ex/x/ex_set.c,user/build/gen/ex/x/ex_subr.c,user/build/gen/ex/x/ex_tagio.c,user/build/gen/ex/x/ex_temp.c,user/build/gen/ex/x/ex_tty.c,user/build/gen/ex/x/ex_unix.c,user/build/gen/ex/x/ex_v.c,user/build/gen/ex/x/ex_vadj.c,user/build/gen/ex/x/ex_vget.c,user/build/gen/ex/x/ex_vmain.c,user/build/gen/ex/x/ex_voper.c,user/build/gen/ex/x/ex_vops.c,user/build/gen/ex/x/ex_vops2.c,user/build/gen/ex/x/ex_vops3.c,user/build/gen/ex/x/ex_vput.c,user/build/gen/ex/x/ex_vwind.c,user/build/gen/ex/x/printf.c:-ltermcap \
	exrecover:usr/sbin:ucb/ex/exrecover.c,ucb/ex/ex_extern.c \
	expreserve:usr/sbin:ucb/ex/expreserve.c \
	csh:bin:bin/csh/alloc11.c,bin/csh/doprnt286.c,bin/csh/printf.c,bin/csh/sh.char.c,bin/csh/sh.dir.c,bin/csh/sh.dol.c,bin/csh/sh.err.c,bin/csh/sh.exp.c,bin/csh/sh.file.c,bin/csh/sh.func.c,bin/csh/sh.glob.c,bin/csh/sh.hist.c,bin/csh/sh.init.c,bin/csh/sh.lex.c,bin/csh/sh.misc.c,bin/csh/sh.parse.c,bin/csh/sh.print.c,bin/csh/sh.proc.c,bin/csh/sh.sem.c,bin/csh/sh.set.c,bin/csh/sh.c,bin/csh/sh.exec.c,bin/csh/sh.time.c,bin/csh/sh.exec2.c \
	mseg:bin:user/mseg/main.c,user/mseg/mseg1.c,user/mseg/mseg2.c \
	ktest:bin:user/ktest/ktest.c,user/ktest/files.c,user/ktest/desc.c,user/ktest/pipes.c,user/ktest/signals.c,user/ktest/times.c,user/ktest/resource.c,user/ktest/ids.c,user/ktest/trace.c,user/ktest/sysctls.c,user/ktest/logs.c,user/ktest/formats.c

include games.mk

pname = $(word 1,$(subst :, ,$(1)))
pdir = $(word 2,$(subst :, ,$(1)))
psrcs = $(subst $(comma), ,$(word 3,$(subst :, ,$(1))))
plibs = $(subst $(comma), ,$(word 4,$(subst :, ,$(1))))
comma := ,
PROGPATHS = $(foreach p,$(PROGS),$(R)/$(call pdir,$(p))/$(call pname,$(p)))

programs: $(PROGPATHS)

# What a program's upstream Makefile passed cc besides.
CFLAGS_diff = '-DDIFF="/bin/diff"' '-DDIFFH="/usr/libexec/diffh"' \
	'-DPR="/bin/pr"'
CFLAGS_make = -I$(TOP)/bin/make -I$(TOP)/bin/ar
CFLAGS_awk = -I$(abspath $(AG)) -I$(TOP)/bin/awk
# fetch's cryptography has its inner loops in assembly.
OBJS_fetch = $(B)/obj/fetch/crypto286.o
$(B)/obj/fetch/crypto286.o: $(ROOT)/usr.bin/fetch/crypto286.s $(DRIVER)
	@mkdir -p $(dir $@)
	$(AS) -o $@ $<
# unzip's CRC is in assembly.
OBJS_unzip = $(B)/obj/unzip/unzip286.o
$(B)/obj/unzip/unzip286.o: $(ROOT)/usr.bin/unzip/unzip286.s $(DRIVER)
	@mkdir -p $(dir $@)
	$(AS) -o $@ $<
CFLAGS_cpp = -Dunix=1 -DFLEXNAMES -I$(TOP)/cc/cpp
CFLAGS_c1 = -I$(TOP)/cc/c1
CFLAGS_f77 = -DTARGET=PDP11 -DFAMILY=DMR -DHERE=I286 -DOUTPUT=BINARY \
	-DPOLISH=POSTFIX -I$(TOP)/usr.bin/f77
CFLAGS_f77pass1 = $(CFLAGS_f77) -M
LDFLAGS_f77pass1 = -T $(ROOT)/user/f77pass1.recipe
$(R)/usr/libexec/f77pass1: f77pass1.recipe
CFLAGS_nm = -I$(TOP)/bin/ar
CFLAGS_ranlib = -I$(TOP)/usr.bin/ranlib -I$(TOP)/bin/ar
CFLAGS_m4 = -DEXTENDED -I$(TOP)/usr.bin/m4
CFLAGS_lex = -Dunix -I$(TOP)/usr.bin/lex
# ftp has more code than a segment: its modules are compiled to call
# through pointers from any (-M), and ftp.recipe places them.
CFLAGS_ftp = -M -I$(TOP)/ucb/ftp
LDFLAGS_ftp = -T $(ROOT)/user/ftp.recipe
$(R)/usr/ucb/ftp: ftp.recipe
CFLAGS_ftpd = -DSETPROCTITLE -I$(TOP)/libexec/ftpd
CFLAGS_finger = -DSECSPERDAY=86400 -DDAYSPERNYEAR=365
# hunt's DEFS, as its Makefile has them.
CFLAGS_hunt = -I$(TOP)/games/hunt -DBROADCAST -DRANDOM -DREFLECT \
	-DMONITOR -DINTERNET -DOOZE -DFLY -DVOLCANO
CFLAGS_hunt.driver = $(CFLAGS_hunt)

# What a program of several code segments gives ld: the recipe that
# places its modules (docs/MEDIUM.md).
LDFLAGS_mseg = -T $(ROOT)/user/mseg/recipe
$(R)/bin/mseg: mseg/recipe
CFLAGS_ex = -I$(TOP)/ucb/ex -DTABS=8 -DLISPCODE -DCHDIR -DFASTTAG
CFLAGS_exrecover = $(CFLAGS_ex)
CFLAGS_expreserve = $(CFLAGS_ex)
LDFLAGS_ex = -T $(ROOT)/user/ex.recipe
$(R)/usr/ucb/ex: ex.recipe
CFLAGS_csh = -DTELL -DFILEC
LDFLAGS_csh = -T $(ROOT)/user/csh.recipe
$(R)/bin/csh: csh.recipe

# A program's objects are build/obj/NAME/*.o; each source is compiled
# with -I its own directory, as upstream's Makefiles did by running cc
# there.
define prog
$(R)/$(call pdir,$(1))/$(call pname,$(1)): $(foreach s,$(call psrcs,$(1)),$(B)/obj/$(call pname,$(1))/$(notdir $(s:.c=.o))) $$(OBJS_$(call pname,$(1))) $(LIBC) $(CRT0) $(LIBS)
	@mkdir -p $$(dir $$@)
	$(CC) -o $$@ $$(LDFLAGS_$(call pname,$(1))) $(foreach s,$(call psrcs,$(1)),$(B)/obj/$(call pname,$(1))/$(notdir $(s:.c=.o))) $$(OBJS_$(call pname,$(1))) $(call plibs,$(1))
# Compile where upstream does, so __FILE__ is the basename in both builds.
$(foreach s,$(call psrcs,$(1)),
$(B)/obj/$(call pname,$(1))/$(notdir $(s:.c=.o)): $(ROOT)/$(s) $(INC)/.made $(DRIVER)
	@mkdir -p $$(dir $$@)
	cd $(ROOT)/$(dir $(s)) && $(CC) -I$(TOP)/$(dir $(s)) \
		$$(CFLAGS_$(call pname,$(1))) -c -o $(abspath $(B)/obj/$(call pname,$(1))/$(notdir $(s:.c=.o))) $(notdir $(s))
)
endef
$(foreach p,$(PROGS),$(eval $(call prog,$(p))))

# awk's objects need the token numbers before any is compiled.
$(patsubst %,$(B)/obj/awk/%.o,awk.g awk.lx proctab b main token tran lib \
	run parse freeze): $(AG)/awk.h

# ------------------------------------------------------------ the root

# The error messages, as mkerrlst would write them on the 286.
$(R)/etc/syserrlst: $(ROOT)/usr.lib/liberrlst/errlst.c $(ROOT)/tools/mkerrlst.py
	@mkdir -p $(dir $@)
	python3 -I $(ROOT)/tools/mkerrlst.py $< $@

# What the boot test compiles on the 286 (cctest/cc.c), as the host's
# passes compile and assemble it.
CCTEST = $(B)/cctest/cc.o
$(CCTEST): cctest/cc.c cctest/cc.h $(DRIVER)
	@mkdir -p $(dir $@)
	cd cctest && $(abspath $(ROOT)/cc/cpp/cpp) -P cc.c $(abspath $(B))/cctest/cc.i
	$(ROOT)/cc/c0/c0 $(B)/cctest/cc.i $(B)/cctest/t1 $(B)/cctest/t2
	$(ROOT)/cc/c1/c1 $(B)/cctest/t1 $(B)/cctest/t2 $(B)/cctest/cc.s
	$(AS) -o $@ $(B)/cctest/cc.s

# and the program cc must make there of cc.c and main.c.
CCPROG = $(B)/cctest/prog
$(CCPROG): cctest/cc.c cctest/main.c cctest/cc.h $(INC)/.made $(LIBC) \
		$(CRT0) $(LIBS) $(DRIVER)
	@mkdir -p $(dir $@)
	cd cctest && LIB286=$(abspath $(B)) $(TOP)/cc/cc286 \
		-o $(abspath $@) cc.c main.c -lm

# What cc needs on the 286: the headers and the libraries.
$(B)/devproto: $(ROOT)/tools/protodev.py $(INC)/.made $(LIBC) $(CRT0) $(LIBS)
	python3 -I $(ROOT)/tools/protodev.py $(abspath $(B)) > $@.tmp
	mv $@.tmp $@

proto.build: proto proto.games $(PROGPATHS) $(R)/etc/syserrlst $(CCTEST) \
		$(CCPROG) $(B)/devproto $(GAMEDATA)
	sed 's|@R@|$(abspath $(R))|g; s|@E@|$(TOP)/etc|g' proto > $@
	cat $(B)/devproto >> $@
	sed 's|@R@|$(abspath $(R))|g; s|@B@|$(abspath $(B))|g; s|@T@|$(TOP)|g' \
		proto.games >> $@

clean:
	rm -rf $(B) proto.build

.PHONY: all libc programs clean
