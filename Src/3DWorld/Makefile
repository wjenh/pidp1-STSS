3dworld.rim: 3dworld.txt
	python3 pass66.py 3dworld.txt
	am1 3dworld.am1

install: 3dworld.rim
	/opt/pidp1-mods/STSS/zeusdisk -d /opt/pidp1-mods/bin/dsk1301 put -m 750 /opt/pidp1-mods/ibm1301m%d \
	SYS 3DWORLD 3dworld.rim

clean:
	rm *.rim *.lst *.am1
