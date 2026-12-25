SHELL := /bin/bash

CACHE_DIR := .cache/upstream
REF_DIR   := reference
README    := README.md

# Repository registry: <name>,<relative_path_under_reference>,<git_url>
REPOS := \
	viabtc,legacy/viabtc_exchange_server,https://github.com/viabtc/viabtc_exchange_server.git \
	exchange_server,rewrite/exchange_server,https://github.com/haipome/exchange_server.git \
	asnw,libs/asnw,https://github.com/haipome/asnw.git \
	hijson,libs/hijson,https://github.com/haipome/hijson.git \
	sdec,libs/sdec,https://github.com/haipome/sdec.git

.DEFAULT_GOAL := pull

.PHONY: pull

pull:
	@set -euo pipefail; \
	mkdir -p "$(CACHE_DIR)"; \
	for entry in $(REPOS); do \
		IFS=',' read -r name rel url <<< "$$entry"; \
		cache="$(CACHE_DIR)/$$name"; \
		dst="$(REF_DIR)/$$rel"; \
		mkdir -p "$$(dirname "$$dst")"; \
		if [ ! -d "$$cache/.git" ]; then \
			echo "==> [$$name] cloning $$url ..."; \
			git clone --depth 1 -q "$$url" "$$cache"; \
			old_sha=""; \
		else \
			old_sha="$$(git -C "$$cache" rev-parse --short=8 HEAD)"; \
			git -C "$$cache" fetch --depth 1 -q origin HEAD; \
			git -C "$$cache" reset --hard -q FETCH_HEAD; \
		fi; \
		new_sha="$$(git -C "$$cache" rev-parse --short=8 HEAD)"; \
		new_date="$$(git -C "$$cache" log -1 --format='%cs')"; \
		new_msg="$$(git -C "$$cache" log -1 --format='%s')"; \
		mkdir -p "$$dst"; \
		rsync -a --delete --exclude='.git' "$$cache/" "$$dst/"; \
		find "$$dst" -mindepth 1 \( \
			-name '.git' -o -name '.github' -o -name '.gitignore' -o -name '.gitattributes' -o \
			-name '.travis.yml' -o -name '.DS_Store' -o -name '__pycache__' -o -name '*.pyc' -o \
			-iname 'LICENSE' -o -iname 'LICENSE.*' -o -iname 'COPYING' -o -iname 'COPYING.*' -o \
			-iname 'CONTRIBUTING.md' -o -iname 'CODE_OF_CONDUCT.md' -o -iname 'SECURITY.md' -o \
			-iname 'CHANGELOG.md' -o -name 'CLAUDE.md' \
		\) -exec rm -rf {} +; \
		find "$$dst" -type f -name 'AGENTS.md' | while IFS= read -r f; do \
			mv "$$f" "$$(dirname "$$f")/UPSTREAM_NOTES.md"; \
		done; \
		if [ -f "$(README)" ]; then \
			python3 -c 'import re,sys; b=chr(96); p,rel,sha,dt=sys.argv[1:5]; t=open(p,encoding="utf-8").read(); pat=re.compile(r"^(\|\s*"+b+"reference/"+re.escape(rel)+b+r"\s*\|\s*[^|]+\|\s*)"+b+r"[0-9a-f]+"+b+r"(\s*\|\s*)[0-9-]+(\s*\|)",re.M); nt,n=pat.subn(r"\g<1>"+b+sha+b+r"\g<2>"+dt+r"\g<3>",t); open(p,"w",encoding="utf-8").write(nt) if n and nt!=t else None' "$(README)" "$$rel" "$$new_sha" "$$new_date"; \
		fi; \
		if [ -z "$$old_sha" ]; then \
			echo "==> [$$name] cloned   @ $$new_sha ($$new_date) - $$new_msg"; \
		elif [ "$$old_sha" != "$$new_sha" ]; then \
			echo "==> [$$name] updated  $$old_sha -> $$new_sha ($$new_date) - $$new_msg"; \
		else \
			echo "==> [$$name] current  @ $$new_sha ($$new_date)"; \
		fi; \
	done; \
	echo ""; \
	echo "==> 同步完成，当前变更概览:"; \
	git status --short "$(REF_DIR)" "$(README)" || true
