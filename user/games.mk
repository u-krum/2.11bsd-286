# 2.11BSD's games, in ../games, as their Makefiles build them; Makefile
# includes this.  PDP-11 assembly (games/pdp) is not built; hunt, which
# needs the network, is in Makefile with the network's programs.
# docs/USERLAND.md, "The games".

PROGS += \
	arithmetic:usr/games:games/arithmetic.c \
	banner:usr/games:games/banner.c \
	bcd:usr/games:games/bcd.c \
	cfscores:usr/games:games/cfscores.c \
	factor:usr/games:games/factor.c \
	fish:usr/games:games/fish.c \
	morse:usr/games:games/morse.c \
	number:usr/games:games/number.c \
	ppt:usr/games:games/ppt.c \
	wump:usr/games:games/wump.c \
	canfield:usr/games:games/canfield.c:-lcurses,-ltermcap \
	rain:usr/games:games/rain.c:-lcurses,-ltermcap \
	worm:usr/games:games/worm.c:-lcurses,-ltermcap \
	worms:usr/games:games/worms.c:-lcurses,-ltermcap \
	primes:usr/games:games/primes.c:-lm \
	adventure:usr/games:games/adventure/done.c,games/adventure/init.c,games/adventure/io.c,games/adventure/main.c,games/adventure/save.c,games/adventure/subr.c,games/adventure/vocab.c,games/adventure/wizard.c \
	atc:usr/games:games/atc/extern.c,user/build/gen/atc/grammar.c,games/atc/input.c,user/build/gen/atc/lex.c,games/atc/list.c,games/atc/log.c,games/atc/main.c,games/atc/tunable.c,games/atc/graphics.c,games/atc/update.c:-ll,-lm,-lcurses,-ltermcap \
	backgammon:usr/games:games/backgammon/allow.c,games/backgammon/board.c,games/backgammon/check.c,games/backgammon/extra.c,games/backgammon/fancy.c,games/backgammon/init.c,games/backgammon/main.c,games/backgammon/move.c,games/backgammon/odds.c,games/backgammon/one.c,games/backgammon/save.c,games/backgammon/subs.c,games/backgammon/table.c,games/backgammon/text.c,games/backgammon/message.c:-ltermcap \
	teachgammon:usr/games:games/backgammon/allow.c,games/backgammon/board.c,games/backgammon/check.c,games/backgammon/data.c,games/backgammon/fancy.c,games/backgammon/init.c,games/backgammon/odds.c,games/backgammon/one.c,games/backgammon/save.c,games/backgammon/subs.c,games/backgammon/table.c,games/backgammon/teach.c,games/backgammon/ttext1.c,games/backgammon/ttext2.c,games/backgammon/tutor.c:-ltermcap \
	battlestar:usr/games:games/battlestar/battlestar.c,games/battlestar/com1.c,games/battlestar/com2.c,games/battlestar/com3.c,games/battlestar/com4.c,games/battlestar/com5.c,games/battlestar/com6.c,games/battlestar/com7.c,games/battlestar/init.c,games/battlestar/cypher.c,games/battlestar/getcom.c,games/battlestar/parse.c,games/battlestar/room.c,games/battlestar/save.c,games/battlestar/fly.c,games/battlestar/misc.c,user/build/gen/battlestar/xxglobals.c,user/build/gen/battlestar/xxdayfile.c,user/build/gen/battlestar/xxnightfile.c,games/battlestar/dayobjs.c,games/battlestar/nightobjs.c,games/battlestar/words.c:-lcurses,-ltermcap \
	boggle:usr/games:games/boggle/boggle.c \
	btlgammon:usr/games:games/btlgammon/btlgammon.c \
	cribbage:usr/games:games/cribbage/extern.c,games/cribbage/crib.c,games/cribbage/support.c,games/cribbage/cards.c,games/cribbage/score.c,games/cribbage/io.c:-lcurses,-ltermcap \
	fortune:usr/games:games/fortune/fortune.c,games/fortune/rnd.c \
	hack:usr/games:games/hack/hack.Decl.c,games/hack/hack.apply.c,games/hack/hack.bones.c,games/hack/hack.c,games/hack/hack.cmd.c,games/hack/hack.do.c,games/hack/hack.do_name.c,games/hack/hack.do_wear.c,games/hack/hack.dog.c,games/hack/hack.eat.c,games/hack/hack.end.c,games/hack/hack.engrave.c,games/hack/hack.fight.c,games/hack/hack.invent.c,games/hack/hack.ioctl.c,games/hack/hack.lev.c,games/hack/hack.main.c,games/hack/hack.makemon.c,games/hack/hack.mhitu.c,games/hack/hack.mklev.c,games/hack/hack.mkmaze.c,games/hack/hack.mkobj.c,games/hack/hack.mkshop.c,games/hack/hack.mon.c,games/hack/hack.monst.c,games/hack/hack.o_init.c,games/hack/hack.objnam.c,games/hack/hack.options.c,games/hack/hack.pager.c,games/hack/hack.potion.c,games/hack/hack.pri.c,games/hack/hack.read.c,games/hack/hack.rip.c,games/hack/hack.rumors.c,games/hack/hack.save.c,games/hack/hack.search.c,games/hack/hack.shk.c,games/hack/hack.shknam.c,games/hack/hack.steal.c,games/hack/hack.termcap.c,games/hack/hack.timeout.c,games/hack/hack.topl.c,games/hack/hack.track.c,games/hack/hack.trap.c,games/hack/hack.tty.c,games/hack/hack.u_init.c,games/hack/hack.unix.c,games/hack/hack.vault.c,games/hack/hack.version.c,games/hack/hack.wield.c,games/hack/hack.wizard.c,games/hack/hack.worm.c,games/hack/hack.worn.c,games/hack/hack.zap.c,games/hack/rnd.c,games/hack/alloc.c:-ltermcap \
	hangman:usr/games:games/hangman/endgame.c,games/hangman/extern.c,games/hangman/getguess.c,games/hangman/getword.c,games/hangman/main.c,games/hangman/playgame.c,games/hangman/prdata.c,games/hangman/prman.c,games/hangman/prword.c,games/hangman/setup.c:-lcurses,-ltermcap \
	mille:usr/games:games/mille/comp.c,games/mille/end.c,games/mille/extern.c,games/mille/init.c,games/mille/mille.c,games/mille/misc.c,games/mille/move.c,games/mille/print.c,games/mille/roll.c,games/mille/save.c,games/mille/types.c,games/mille/varpush.c:-lcurses,-ltermcap \
	monop:usr/games:games/monop/monop.c,games/monop/cards.c,games/monop/execute.c,games/monop/getinp.c,games/monop/houses.c,games/monop/jail.c,games/monop/misc.c,games/monop/morg.c,games/monop/print.c,games/monop/prop.c,games/monop/rent.c,games/monop/roll.c,games/monop/spec.c,games/monop/strcmp.c,games/monop/trade.c \
	phantasia:usr/games/lib/phantasia:games/phantasia/main.c,games/phantasia/func0.c,games/phantasia/func1.c,games/phantasia/func2.c,games/phantasia/fight.c:-lm,-lcurses,-ltermcap \
	setfiles:usr/games/lib/phantasia:games/phantasia/setfiles.c:-lm,-lcurses,-ltermcap \
	quiz:usr/games:games/quiz/quiz.c \
	robots:usr/games:games/robots/extern.c,games/robots/init_field.c,games/robots/main.c,games/robots/make_level.c,games/robots/move.c,games/robots/move_robs.c,games/robots/play_level.c,games/robots/query.c,games/robots/rnd_pos.c,games/robots/score.c,games/robots/flush_in.c:-lcurses,-ltermcap \
	rogue:usr/games:games/rogue/curses.c,games/rogue/hit.c,games/rogue/init.c,games/rogue/inventory.c,games/rogue/level.c,games/rogue/machdep.c,games/rogue/main.c,games/rogue/message.c,games/rogue/monster.c,games/rogue/move.c,games/rogue/object.c,games/rogue/pack.c,games/rogue/play.c,games/rogue/random.c,games/rogue/ring.c,games/rogue/room.c,games/rogue/save.c,games/rogue/score.c,games/rogue/spec_hit.c,games/rogue/throw.c,games/rogue/trap.c,games/rogue/use.c,games/rogue/zap.c:-lcurses,-ltermcap \
	sail:usr/games:games/sail/main.c,games/sail/pl_main.c,games/sail/pl_1.c,games/sail/pl_2.c,games/sail/pl_3.c,games/sail/pl_4.c,games/sail/pl_5.c,games/sail/pl_6.c,games/sail/pl_7.c,games/sail/dr_main.c,games/sail/dr_1.c,games/sail/dr_2.c,games/sail/dr_3.c,games/sail/dr_4.c,games/sail/dr_5.c,games/sail/lo_main.c,games/sail/assorted.c,games/sail/game.c,games/sail/globals.c,games/sail/misc.c,games/sail/parties.c,games/sail/sync.c,games/sail/version.c:-lcurses,-ltermcap \
	snake:usr/games:games/snake/snake.c,games/snake/move.c:-lm,-ltermcap \
	snscore:usr/games:games/snake/snscore.c \
	busy:usr/games/lib:games/snake/busy.c \
	trek:usr/games:games/trek/abandon.c,games/trek/attack.c,games/trek/autover.c,games/trek/capture.c,games/trek/check_out.c,games/trek/checkcond.c,games/trek/compkl.c,games/trek/computer.c,games/trek/damage.c,games/trek/damaged.c,games/trek/dcrept.c,games/trek/destruct.c,games/trek/dock.c,games/trek/dumpgame.c,games/trek/dumpme.c,games/trek/dumpssradio.c,games/trek/events.c,games/trek/externs.c,games/trek/getcodi.c,games/trek/getpar.c,games/trek/help.c,games/trek/impulse.c,games/trek/initquad.c,games/trek/kill.c,games/trek/klmove.c,games/trek/lose.c,games/trek/lrscan.c,games/trek/main.c,games/trek/move.c,games/trek/nova.c,games/trek/out.c,games/trek/phaser.c,games/trek/play.c,games/trek/ram.c,games/trek/ranf.c,games/trek/rest.c,games/trek/schedule.c,games/trek/score.c,games/trek/setup.c,games/trek/setwarp.c,games/trek/shell.c,games/trek/shield.c,games/trek/snova.c,games/trek/srscan.c,games/trek/systemname.c,games/trek/torped.c,games/trek/utility.c,games/trek/visual.c,games/trek/warp.c,games/trek/win.c,games/trek/cgetc.c:-lm \
	warp:usr/games:games/warp/bang.c,games/warp/init.c,games/warp/intrp.c,games/warp/move.c,games/warp/object.c,games/warp/play.c,games/warp/score.c,games/warp/sig.c,games/warp/term.c,games/warp/them.c,games/warp/us.c,games/warp/util.c,games/warp/version.c,games/warp/warp.c,games/warp/weapon.c:-ltermcap,-lm \
	words1:usr/games/lib:games/words/words1.c

# What each upstream Makefile passed cc besides.
CFLAGS_atc = -DBSD '-DDEST="/usr/games/lib/atc/"' -I$(TOP)/games/atc \
	-I$(abspath $(B)/gen/atc)
CFLAGS_backgammon = -DV7 -w
CFLAGS_teachgammon = $(CFLAGS_backgammon)
CFLAGS_battlestar = -I$(TOP)/games/battlestar
CFLAGS_monop = -w
# the unmatched quote is upstream's: phant.h closes it
CFLAGS_phantasia = '-DPATH="/usr/games/lib/phantasia' '-DWIZARD="daemon"' \
	-DUID=1 -DRAND=32768.0 '-DACCESS="r+"' -DENEMY -DBSD42
CFLAGS_setfiles = $(CFLAGS_phantasia)
CFLAGS_robots = -DMAX_PER_UID=5
CFLAGS_rogue = -DUNIX -DUNIX_BSD4_2
CFLAGS_snake = -DCHECKBUSY
CFLAGS_snscore = $(CFLAGS_snake)
CFLAGS_busy = $(CFLAGS_snake)

# The games with more than 64K of code (docs/MEDIUM.md); the recipes are
# tools/ldplace.py's.
LDFLAGS_battlestar = -T $(ROOT)/user/games/battlestar.recipe
$(R)/usr/games/battlestar: games/battlestar.recipe
LDFLAGS_hack = -T $(ROOT)/user/games/hack.recipe
$(R)/usr/games/hack: games/hack.recipe
LDFLAGS_phantasia = -T $(ROOT)/user/games/phantasia.recipe
$(R)/usr/games/lib/phantasia/phantasia: games/phantasia.recipe
LDFLAGS_rogue = -T $(ROOT)/user/games/rogue.recipe
$(R)/usr/games/rogue: games/rogue.recipe
LDFLAGS_sail = -T $(ROOT)/user/games/sail.recipe
$(R)/usr/games/sail: games/sail.recipe
LDFLAGS_trek = -T $(ROOT)/user/games/trek.recipe
$(R)/usr/games/trek: games/trek.recipe
LDFLAGS_warp = -T $(ROOT)/user/games/warp.recipe
$(R)/usr/games/warp: games/warp.recipe

# atc's grammar and scanner.
ATCGEN = $(ROOT)/user/$(B)/gen/atc
$(ATCGEN)/grammar.c: $(ROOT)/games/atc/grammar.y $(YACC)
	@mkdir -p $(B)/gen/atc
	cd $(B)/gen/atc && $(abspath $(YACC)) -d $(abspath $<)
	mv $(B)/gen/atc/y.tab.c $@

$(ATCGEN)/lex.c: $(ROOT)/games/atc/lex.l $(LEX) $(ATCGEN)/grammar.c
	$(LEX) -t $< > $@.tmp
	mv $@.tmp $@

$(B)/obj/atc/lex.o: $(ATCGEN)/grammar.c

# battlestar's mkstr, built for the host, takes the descriptions out of
# three sources into battle_strings, which the game reads; the order is
# the one its Makefile's objects give.
BSGEN = $(ROOT)/user/$(B)/gen/battlestar
BSSRC = globals dayfile nightfile
$(B)/host/battlestar-mkstr: $(ROOT)/games/battlestar/mkstr.c
	@mkdir -p $(dir $@)
	$(HOSTCC) $(HOSTCFLAGS) -o $@ $<

$(BSGEN)/.made: $(B)/host/battlestar-mkstr \
		$(BSSRC:%=$(ROOT)/games/battlestar/%.c)
	@rm -rf $(B)/gen/battlestar
	@mkdir -p $(B)/gen/battlestar
	cd $(B)/gen/battlestar && for f in $(BSSRC); do \
		ln -s $(TOP)/games/battlestar/$$f.c $$f.c && \
		$(abspath $(B))/host/battlestar-mkstr - battle_strings xx \
			$$f.c || exit 1; done
	@touch $@

$(BSSRC:%=$(BSGEN)/xx%.c): $(BSGEN)/.made ;

# The data files made here: fortunes.dat and cards.pck (see
# tools/gamedata.py), and warp's maps, by its sm.
GD = $(B)/gamedata
$(GD)/fortunes.dat: $(ROOT)/tools/gamedata.py $(ROOT)/games/fortune/scene \
		$(ROOT)/games/fortune/obscene
	@mkdir -p $(GD)
	python3 -I $< fortunes $(ROOT)/games/fortune/scene \
		$(ROOT)/games/fortune/obscene $@

$(GD)/cards.pck: $(ROOT)/tools/gamedata.py $(ROOT)/games/monop/cards.inp
	@mkdir -p $(GD)
	python3 -I $< cards $(ROOT)/games/monop/cards.inp $@

$(B)/host/sm: $(ROOT)/games/warp/sm.c
	@mkdir -p $(dir $@)
	$(HOSTCC) $(HOSTCFLAGS) -o $@ $<

SMAPS = $(foreach n,0 1 2 3 4 5 6 7,$(GD)/smap.$(n))
$(GD)/smap.%: $(ROOT)/games/warp/smp.% $(B)/host/sm
	@mkdir -p $(GD)
	$(B)/host/sm < $< > $@.tmp
	mv $@.tmp $@

GAMEDATA = $(GD)/fortunes.dat $(GD)/cards.pck $(SMAPS) $(BSGEN)/.made
