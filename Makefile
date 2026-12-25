install:
	@echo "Be sure your pidp1.config settings match zeus.config here!"
	bash zeuskit.sh install

uninstall:
	@-test -d /opt/pidp1-mods/STSS && rm -rf /opt/pidp1-mods/STSS || true
	@-test -f /opt/pidp1-mods/bin/readdpy && rm -f /opt/pidp1-mods/bin/readdpy || true
	@echo /opt/pidp1-mods/STSS and /opt/pidp1-mods/bin/readdpy have been deleted.
	@echo Deleting /usr/local/bin/readdpy using sudo, your password might be needed.
	@-test -f /usr/local/bin/readdpy && sudo rm /usr/local/bin/readdpy || true
