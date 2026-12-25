install:
	@echo "Be sure your pidp1.config settings match zeus.config here!"
	bash zeuskit.sh install

uninstall:
	@-test -d /opt/pidp1-mods/STSS && rm -rf /opt/pidp1-mods/STSS || true
	@-test -d /opt/pidp1-mods/Tools/Readdpy && rm -rf /opt/pidp1-mods/Tools/Readdpy || true
	@-test -f /opt/pidp1-mods/bin/readdpy && rm -f /opt/pidp1-mods/bin/readdpy || true
	@echo /opt/pidp1-mods/STSS, Tools/Readdpy, and bin/readdpy have been deleted.
	@echo The disk images, /opt/pidp1-mods/ibm1301m0 and ibm1301m1, have been left.
	@echo Deleting /usr/local/bin/readdpy using sudo, your password might be needed.
	@-test -L /usr/local/bin/readdpy -o -f /usr/local/bin/readdpy && sudo rm /usr/local/bin/readdpy || true
