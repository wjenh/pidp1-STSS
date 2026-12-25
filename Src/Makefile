# Builds Zeus and its host tools. Everything built goes in build, but for the host tools.
#
# make            the host tools zeusdisk, passtape and tv2pass, which need only a C compiler
# make tape       the system tape, build/zeussys.rim
# make programs   the tapes of the programs on the disk, among them build/raid6/zeusddt.rim
# make tvtext     TVEDIT's source as a PASS text, build/zeustv.txt
# make prebuilt   the system tape and new disk images, put in ../prebuilt for zeuskit.sh to install
# make clean      removes everything built, but not ../prebuilt
#
# All but the host tools need an installed pidp1-mods, in PIDP1.

PIDP1=/opt/pidp1-mods

CC=gcc -g -Wall -Wextra
AM1=$(PIDP1)/bin/am1 -I$(PIDP1)/Am1Includes
ZD=./zeusdisk -d $(PIDP1)/bin/dsk1301
IMAGE=build/ibm1301m%d
PREBUILT=../prebuilt

TOOLS=zeusdisk passtape tv2pass
SYSTEM=zeussys.am1 zeuscore.am1 zeusboot.am1 zeusintp.am1 zeuserr.am1 zeusice.am1 zeusext.am1 \
    zeustty.am1 zeuschars.am1 zeuspriv.am1 zeus1301.am1 zeusmany.am1 zeuscalls.am1 zeusrvts.am1 \
    zeustabc.am1 zeusfile.am1 zeustape.am1 zeusdpy.am1
SHARED=zeus.ah zeusdisk.h zeusulib.am1 zeusuini.am1 zeustext.am1
PROGRAMS=zeusedit zeuspass zeusddt zeuscalc zeuswise zeustv zeusgogol zeuslist zeusmerge zeustxcopy
TEXTS=readdemo zeusacct
TAPES=$(PROGRAMS:%=build/%.rim) build/raid6/zeusddt.rim $(TEXTS:%=build/%.rim)

all: $(TOOLS)

zeusdisk: zeusdisk.c zeusdisk.h Makefile
	$(CC) zeusdisk.c -o zeusdisk

passtape: passtape.c passmodel.c passmodel.h Makefile
	$(CC) passtape.c passmodel.c -o passtape

tv2pass: tv2pass.c passmodel.c passmodel.h Makefile
	$(CC) tv2pass.c passmodel.c -o tv2pass

tape: build/zeussys.rim

programs: $(TAPES)

tvtext: build/zeustv.txt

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

$(TEXTS:%=build/%.rim): build/%.rim: %.txt passtape zeus.ah zeuspass.am1 zeusrvts.am1
	@mkdir -p build
	./passtape . $< $@

build/zeustv.txt: zeustv.am1 tv2pass zeus.ah zeuspass.am1 zeusrvts.am1
	@mkdir -p build
	./tv2pass . $@

# The accounts, and each program with the magic number and name its command looks for.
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
	$(ZD) put -t -m 500 $(IMAGE) G100 SAMPLE ../sample.txt
	$(ZD) put -t -m 501 $(IMAGE) G100 READDEMO readdemo.txt
	$(ZD) put -m 706 $(IMAGE) SYS READDEMO build/readdemo.rim
	$(ZD) put -t -m 502 $(IMAGE) G100 ACCT zeusacct.txt
	$(ZD) put -m 702 $(IMAGE) SYS ACCT build/zeusacct.rim
	gzip -9 -n -c build/ibm1301m0 > build/ibm1301m0.gz
	gzip -9 -n -c build/ibm1301m1 > build/ibm1301m1.gz
	@mkdir -p $(PREBUILT)
	cp build/zeussys.rim build/ibm1301m0.gz build/ibm1301m1.gz $(PREBUILT)

clean:
	@rm -rf build
	@rm -f $(TOOLS)

.PHONY: all tape programs tvtext prebuilt clean
