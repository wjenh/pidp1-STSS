# Builds Zeus and its host tools.
# Everything built goes in build except for the host tools.
#
# make            the host tools zeusdisk, passtape, tv2pass and am1pass
# make tape       the system tape, build/zeussys.rim
# make programs   the tapes of the programs on the disk
# make tvtext     TVEDIT's source as PASS source, build/zeustv.txt
# make texts      other program sources in PASS,in build/text, and a file for each bank of
#                 PASS, DDT and the system itself in pass, raid5, raid6 and sys
# make prebuilt   the system tape and new disk images, in ../prebuilt for zeuskit.sh to install
# make clean      removes everything built except for ../prebuilt
#
# All except the host tools need an installed pidp1-mods in PIDP1.

PIDP1=/opt/pidp1-mods

CC=gcc -g -Wall -Wextra
AM1=$(PIDP1)/bin/am1 -I$(PIDP1)/Am1Includes
ZD=./zeusdisk -d $(PIDP1)/bin/dsk1301
IMAGE=build/ibm1301m%d
PREBUILT=../prebuilt

TOOLS=zeusdisk passtape tv2pass am1pass
SYSTEM=zeussys.am1 zeuscore.am1 zeusboot.am1 zeusintp.am1 zeuserr.am1 zeusice.am1 zeusext.am1 \
    zeustty.am1 zeuschars.am1 zeuspriv.am1 zeus1301.am1 zeusmany.am1 zeuscalls.am1 zeusrvts.am1 \
    zeustabc.am1 zeusfile.am1 zeustape.am1 zeusdpy.am1
SHARED=zeus.ah zeusdisk.h zeusulib.am1 zeusuini.am1 zeusuend.am1 zeustext.am1
PROGRAMS=zeusedit zeuspass zeusddt zeuscalc zeuswise zeustv zeusgogol zeuslist zeusmerge zeustxcopy \
    zeusparts zeuspatch zeussystape
TEXTS=readdemo zeusacct 3DWorld/3dworld
CONVERTED=zeuscalc zeuswise zeuslist zeusmerge zeustxcopy zeusedit zeusgogol zeusparts \
    zeuspatch zeussystape
PASSBANKS=0 1 2 3 4 5 6 7
RAID5BANKS=0 1 2 3 4
RAID6BANKS=0 1 2 3 4 5
SYSTEMBANKS=0 1 2 3 5 6 7 10 11 12
TAPES=$(PROGRAMS:%=build/%.rim) build/raid6/zeusddt.rim $(TEXTS:%=build/%.rim)

all: $(TOOLS)

zeusdisk: zeusdisk.c zeusdisk.h Makefile
	$(CC) zeusdisk.c -o zeusdisk

passtape: passtape.c passmodel.c passmodel.h Makefile
	$(CC) passtape.c passmodel.c -o passtape

tv2pass: tv2pass.c passmodel.c passmodel.h Makefile
	$(CC) tv2pass.c passmodel.c -o tv2pass

am1pass: am1pass.c am1source.c am1source.h passmodel.c passmodel.h Makefile
	$(CC) am1pass.c am1source.c passmodel.c -o am1pass

tape: build/zeussys.rim

programs: $(TAPES)

tvtext: build/zeustv.txt

texts: $(CONVERTED:%=build/text/%.txt) $(PASSBANKS:%=build/text/pass/bank%.txt) \
    $(RAID5BANKS:%=build/text/raid5/bank%.txt) $(RAID6BANKS:%=build/text/raid6/bank%.txt) \
    $(SYSTEMBANKS:%=build/text/sys/bank%.txt)

build/zeussys.rim: $(SYSTEM) $(SHARED)
	@mkdir -p build
	cd build && $(AM1) ../zeussys.am1

$(PROGRAMS:%=build/%.rim): build/%.rim: %.am1 $(SHARED)
	@mkdir -p build
	cd build && $(AM1) ../$<

# RAID6's build of the DDT.
build/raid6/zeusddt.rim: zeusddt.am1 $(SHARED)
	@mkdir -p build/raid6
	cd build/raid6 && $(AM1) -DRAID6 ../../zeusddt.am1

$(TEXTS:%=build/%.rim): build/%.rim: %.txt passtape zeus.ah zeuspass.am1 zeusrvts.am1 \
    zeuschars.am1
	@mkdir -p build
	./passtape . $< $@

build/zeustv.txt: zeustv.am1 tv2pass zeus.ah zeuspass.am1 zeusrvts.am1
	@mkdir -p build
	./tv2pass . $@

# An STSS 'text' made from what am1 produces.
# The dump is made first since am1 removes the preprocessed source unless told to keep it.
$(CONVERTED:%=build/text/%.txt): build/text/%.txt: %.am1 $(SHARED) am1pass zeuspass.am1 zeusrvts.am1
	@mkdir -p build/text
	cd build/text && $(AM1) -T ../../$< && $(AM1) -d -k ../../$<
	./am1pass . build/text/$* $@

# PASS's source, bank 0 its block and bank k its part k, which PARTS puts in its file.
# The block has too many names for PASS so its source keeps its local scopes as blocks.
build/text/pass/zeuspass.dmp: zeuspass.am1 $(SHARED)
	@mkdir -p build/text/pass
	cd build/text/pass && $(AM1) -T ../../../$< && $(AM1) -d -k ../../../$<

$(PASSBANKS:%=build/text/pass/bank%.txt): build/text/pass/bank%.txt: \
    build/text/pass/zeuspass.dmp am1pass zeuspass.am1 zeusrvts.am1
	./am1pass . build/text/pass/zeuspass $@ -b $* $(if $(filter 0,$*),--blocks)

# DDT's source, bank 0 its block and bank k its part k, which PARTS puts in its file.
# PASS's block ends at 7717, so RAID6's parts after it are assembled 400 lower.
build/text/raid5/zeusddt.dmp build/text/raid6/zeusddt.dmp: build/text/%/zeusddt.dmp: \
    zeusddt.am1 $(SHARED)
	@mkdir -p build/text/$*
	cd build/text/$* && $(AM1) -T $(if $(filter raid6,$*),-DRAID6) ../../../$< \
	    && $(AM1) -d -k $(if $(filter raid6,$*),-DRAID6) ../../../$<

$(RAID5BANKS:%=build/text/raid5/bank%.txt): build/text/raid5/bank%.txt: \
    build/text/raid5/zeusddt.dmp am1pass zeuspass.am1 zeusrvts.am1
	./am1pass . build/text/raid5/zeusddt $@ -b $*

$(RAID6BANKS:%=build/text/raid6/bank%.txt): build/text/raid6/bank%.txt: \
    build/text/raid6/zeusddt.dmp am1pass zeuspass.am1 zeusrvts.am1
	./am1pass . build/text/raid6/zeusddt $@ -b $* $(if $(filter 1 3 4 5,$*),-l 400)

# The system's sources
build/text/sys/zeussys.dmp: $(SYSTEM) $(SHARED)
	@mkdir -p build/text/sys
	cd build/text/sys && $(AM1) -T ../../../zeussys.am1 && $(AM1) -d -k ../../../zeussys.am1

$(SYSTEMBANKS:%=build/text/sys/bank%.txt): build/text/sys/bank%.txt: \
    build/text/sys/zeussys.dmp am1pass zeuspass.am1 zeusrvts.am1
	./am1pass . build/text/sys/zeussys $@ -b $*

# The accounts and each program with the magic number and name its command looks for.
prebuilt: zeusdisk build/zeussys.rim $(TAPES)
	$(ZD) make -f $(IMAGE)
	$(ZD) account $(IMAGE) add GUEST G100
	$(ZD) account $(IMAGE) add STAFF S965
	$(ZD) put -m 388 $(IMAGE) SYS ATE build/zeusedit.rim
	$(ZD) put -m 34 $(IMAGE) SYS PASS build/zeuspass.rim
	$(ZD) put -m 383 $(IMAGE) SYS XRAID build/zeusddt.rim
	$(ZD) put -m 381 $(IMAGE) SYS RAID build/raid6/zeusddt.rim
	$(ZD) put -m 704 $(IMAGE) SYS CALC build/zeuscalc.rim
	$(ZD) put -m 703 $(IMAGE) SYS WISE build/zeuswise.rim
	$(ZD) put -m 378 $(IMAGE) SYS XTV build/zeustv.rim
	$(ZD) put -m 705 $(IMAGE) SYS GOGOL build/zeusgogol.rim
	$(ZD) put -m 340 $(IMAGE) SYS LIST build/zeuslist.rim
	$(ZD) put -m 77 $(IMAGE) SYS MERGE build/zeusmerge.rim
	$(ZD) put -m 387 $(IMAGE) SYS XTXCOPY build/zeustxcopy.rim
	$(ZD) put -m 701 $(IMAGE) SYS PARTS build/zeusparts.rim
	$(ZD) put -m 700 $(IMAGE) SYS PATCH build/zeuspatch.rim
	$(ZD) put -m 707 $(IMAGE) SYS SYSTAPE build/zeussystape.rim
	$(ZD) put -t -m 500 $(IMAGE) G100 SAMPLE ../sample.txt
	$(ZD) put -t -m 501 $(IMAGE) G100 READDEMO readdemo.txt
	$(ZD) put -m 706 $(IMAGE) SYS READDEMO build/readdemo.rim
	$(ZD) put -t -m 502 $(IMAGE) G100 ACCT zeusacct.txt
	$(ZD) put -m 702 $(IMAGE) SYS ACCT build/zeusacct.rim
	$(ZD) put -t -m 503 $(IMAGE) G100 3DWORLD 3DWorld/3dworld.txt
	$(ZD) put -m 708 $(IMAGE) SYS 3DWORLD build/3dworld.rim
	gzip -9 -n -c build/ibm1301m0 > build/ibm1301m0.gz
	gzip -9 -n -c build/ibm1301m1 > build/ibm1301m1.gz
	@mkdir -p $(PREBUILT)
	cp build/zeussys.rim build/ibm1301m0.gz build/ibm1301m1.gz $(PREBUILT)

clean:
	@rm -rf build
	@rm -f $(TOOLS)

.PHONY: all tape programs tvtext texts prebuilt clean
