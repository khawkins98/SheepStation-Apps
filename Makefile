.DEFAULT_GOAL := build
override PINNED_IMAGE := $(shell cat tools/retro68.lock)
IMAGE := $(PINNED_IMAGE)
.PHONY: build doctor package verify test toolchain check-toolchain
toolchain:
	bash tools/retro68.sh --build
build: doctor
	@mkdir -p build
	docker run --rm --pull=never $(DOCKER_USER) --platform linux/amd64 --network=none -v "$(CURDIR):/src:ro" -v "$(CURDIR)/build:/src/build" -w /src "$(IMAGE)" sh -ec 'cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=/Retro68-build/toolchain/powerpc-apple-macos/cmake/retroppc.toolchain.cmake -DCMAKE_BUILD_TYPE=Release && cmake --build build --parallel 2'
check-toolchain:
	@command -v docker >/dev/null || { echo "Missing command docker" >&2; exit 1; }
	@bash tools/retro68.sh
# Reject deferred overrides before they can change with the recipe target.
ifneq ($(value IMAGE),$(PINNED_IMAGE))
	@echo "IMAGE must match tools/retro68.lock" >&2; exit 1
endif
doctor: check-toolchain
	@for t in git python3 cc shasum hformat hmkdir hcopy hattrib humount; do command -v $$t || { echo "Missing command $$t"; exit 1; }; done
	@python3 -c 'import sys; sys.exit(0 if sys.version_info >= (3,10) else "Python 3.10 or later is required")'
package: build
	python3 tools/package.py
verify:
	python3 tools/verify.py out
test:
	@mkdir -p build
	cc -std=c11 -O2 -Wall -Wextra -Werror tests/harbor_watch.c -o build/harbor_watch
	build/harbor_watch
	python3 apps/HarborWatch/icon.py --check
	python3 tests/compiler_pin.py
	python3 -B tests/rust_ppc_pin.py
	python3 -B tests/first_app_rust_forks.py --synthetic
	cc -std=c11 -Wall -Wextra -Werror -DRUST_HOST_ORACLE_ONLY tests/sheep_count_rust.c -o build/sheep_count_rust_oracle
	build/sheep_count_rust_oracle
	python3 -B tests/rust_abi_forks.py --synthetic
	python3 -B tests/test_rust_abi_report.py --self-test
	python3 -B tests/batch_image_forks.py --synthetic
	cc -std=c11 -Wall -Wextra -Werror -Iapps/SheepBatchImage -Iapps/SheepBatchImage/filter tests/batch_image_c_ref.c -o build/batch_image_c_ref
	build/batch_image_c_ref
	cc -std=c11 -Wall -Wextra -Werror -Iapps/SheepBatchImage -Iapps/SheepBatchImage/filter tests/batch_engine_host.c -o build/batch_engine_host
	build/batch_engine_host
	cc -std=c11 -Wall -Wextra -Werror -DRUST_ABI_HOST_ORACLE_ONLY -Ikit/SheepKit tests/rust_abi_host.c -o build/rust_abi_host_oracle
	build/rust_abi_host_oracle
	cc -std=c11 -Wall -Wextra -Werror -ffp-contract=off tests/native_photo.c examples/NativePhoto/port.c -lm -o build/native_photo
	build/native_photo
	cc -std=c11 -Wall -Wextra -Werror -Wno-multichar -Wno-unused-function -Itests/native_photo -Ikit/SheepKit tests/native_save.c examples/NativePhoto/port.c -lm -o build/native_save
	build/native_save
	python3 tests/volume_icons.py
	python3 -B tests/test_guest_report_capacity.py
	python3 -B tools/guest_contract.py --check
	python3 -B tests/test_guest_contract.py
	python3 -B tests/test_guest_tools_bundle.py
	python3 -B tests/test_guest_tools_sources.py
	python3 -B tests/test_guest_tool_fixes.py
	python3 -B tests/test_fetch_guest.py
	python3 -B tests/test_disk_guest.py
	python3 -B tests/test_cue_guest.py
	python3 -B tests/test_script_guest.py
	python3 -B tests/test_wave_guest.py
	python3 -B tests/test_dispatch_guest.py
	python3 -B tests/test_scout_guest.py
	python3 -B tests/test_shell_guest.py
	python3 -B tests/test_commander_guest.py
	python3 -B tests/test_archive_guest.py
	python3 -B tests/test_vault_guest.py
	python3 -B tests/test_guest_forks.py
	python3 -B tests/test_recovery_forks.py
	python3 -B tests/test_fetch_failure.py
	@mkdir -p build
	cc -std=c11 -Wall -Wextra -Werror -Ikit/SheepKit tests/manual_verify.c -o build/manual_verify
	build/manual_verify
	cc -std=c11 -Wall -Wextra -Werror tests/fetch_polling.c -o build/fetch_polling
	build/fetch_polling
	cc -std=c11 -Wall -Wextra -Werror tests/fetch_queue.c -o build/fetch_queue
	build/fetch_queue
	cc -std=c11 -Wall -Werror -Wno-unused-function -Ikit/SheepKit tests/editor_replace.c -o build/editor_replace
	build/editor_replace
	cc -std=gnu11 -Wall -Wextra -Werror -Wno-trigraphs -Wno-multichar -Wno-unused-function tests/editor_save.c -o build/editor_save
	build/editor_save
	cc -std=c11 -Wall -Wextra -Werror tests/vault_recovery.c -o build/vault_recovery
	build/vault_recovery
	cc -std=c11 -Wall -Wextra -Werror tests/fetch_rate.c -o build/fetch_rate
	build/fetch_rate
	cc -std=c11 -Wall -Wextra -Werror -Wno-multichar tests/palette_layout.c -o build/palette_layout
	build/palette_layout
	cc -std=c11 -Wall -Wextra -Werror tests/monitor_history.c -o build/monitor_history
	build/monitor_history
	cc -std=c11 -Wall -Wextra -Werror tests/wave_tracks.c -o build/wave_tracks
	build/wave_tracks
	cc -std=c11 -Wall -Wextra -Werror -Wno-unused-function -Ikit/SheepKit tests/edit_navigation.c -o build/edit_navigation
	build/edit_navigation
	python3 tests/setup_plan.py
	python3 tests/record_dictionary.py
	cc -std=c11 -Wall -Wextra -Werror -Wno-unused-variable -Wno-unused-parameter -Wno-multichar -Itests/record -Ikit/SheepKit tests/record.c -o build/record
	build/record
	python3 tests/warm.py
	cc -std=c11 -Wall -Wextra -Werror -Wno-multichar tests/archive_destination.c -o build/archive_destination
	build/archive_destination
	cc -std=c11 -Wall -Wextra -Werror -Wno-multichar tests/parcel_folder.c -o build/parcel_folder
	build/parcel_folder
	cc -std=c11 -Wall -Wextra -Werror tests/commander_compare.c -o build/commander_compare
	build/commander_compare
	cc -std=c11 -Wall -Wextra -Werror tests/scout_search.c -o build/scout_search
	build/scout_search
	cc -std=c11 -Wall -Wextra -Werror tests/script_terms.c -o build/script_terms
	python3 tests/script_terms.py
	cc -std=c11 -Wall -Wextra -Werror tests/cue_links.c -o build/cue_links
	build/cue_links
	cc -std=c11 -Wall -Wextra -Werror tests/monitor_changes.c -o build/monitor_changes
	build/monitor_changes
	cc -std=c11 -Wall -Wextra -Werror -Ikit/SheepKit tests/edit_search.c -o build/edit_search
	build/edit_search
	cc -std=c11 -Wall -Wextra -Werror -Wno-multichar tests/edit_drop.c -o build/edit_drop
	build/edit_drop
	cc -std=c11 -Wall -Wextra -Werror -Ikit/SheepKit tests/Overview/codec.c -o build/overview_codec
	build/overview_codec
	cc -std=c11 -Wall -Wextra -Werror -Wno-multichar -Ikit/SheepKit tests/Overview/request.c -o build/overview_request
	build/overview_request
	$(CXX) -std=c++11 -Wall -Wextra -Werror tests/press_manifest.cpp -o build/press_manifest
	build/press_manifest
	cc -std=c11 -Wall -Wextra -Werror tests/carbon_plan.c -o build/carbon_plan
	build/carbon_plan
	cc -std=c11 -Wall -Wextra -Werror -Ikit/SheepKit tests/station.c -o build/station
	python3 tests/station.py
	cc -std=c11 -Wall -Wextra -Werror -Ikit/SheepKit -Iapps/SheepDisk tests/native_station.c -o build/native_station
	build/native_station
	cc -std=c11 -O2 -Wall -Wextra -Werror -Ikit/SheepKit tests/usage.c -o build/usage
	build/usage
	cc -std=c11 -O2 -Wall -Wextra -Werror -Wno-unused-function -Ikit/SheepKit tests/snapshot.c -o build/snapshot
	build/snapshot
	cc -Wall -Werror -Iapps/CueSheet tests/fixtures.c -o build/fixtures
	build/fixtures
	cc -std=c11 -O2 -Wall -Wextra -Werror -Wno-unused-function -Iapps/CueSheet tests/stream.c -o build/stream
	build/stream

.PHONY: suite extended pressview
suite: package
	python3 tools/suite.py
	cd out/suite && shasum -a 256 -c SHA256SUMS
pressview: doctor
	bash tools/pressview.sh
extended: package pressview
	python3 tools/suite.py --pressview
	cd out/extended && shasum -a 256 -c SHA256SUMS

.PHONY: regression
regression:
	python3 tests/regression.py

.PHONY: test-depot
test-depot: build
	python3 tests/depot.py

.PHONY: setup setup-extended setup-binary doctor-extended
setup: doctor package
	python3 tools/suite.py --setup
	cd out/setup && shasum -a 256 -c SHA256SUMS
setup-extended: doctor-extended package pressview
	python3 tools/suite.py --setup --pressview
	cd out/setup-extended && shasum -a 256 -c SHA256SUMS
doctor-extended: doctor
	@command -v swift || { echo "Install Swift for PressView"; exit 1; }
	@test -n "$(CLASSIC_SDK)" && git -C "$(CLASSIC_SDK)" cat-file -e "$$(cat tools/classic-sdk.lock)^{commit}" || { echo 'Set CLASSIC_SDK to a checkout containing the pinned revision in tools/classic-sdk.lock'; exit 1; }
setup-binary: check-toolchain
	docker run --rm --pull=never $(DOCKER_USER) --platform linux/amd64 --network=none -v "$(CURDIR):/src:ro" -v "$(CURDIR)/build:/src/build" -w /src "$(IMAGE)" sh -ec 'cmake -S . -B build/setup -DBUILD_SUITE_SETUP=ON -DCMAKE_TOOLCHAIN_FILE=/Retro68-build/toolchain/powerpc-apple-macos/cmake/retroppc.toolchain.cmake -DCMAKE_BUILD_TYPE=Release && cmake --build build/setup --parallel 2 --target SheepSetup_APPL'

.PHONY: profile-tools
profile-tools: doctor
	@command -v unar || { echo "Install unar for the private System Profile trial"; exit 1; }
	bash buildprobe
	bash buildcarbon

# Private convenience builds are deliberately separate from setup and release
# outputs. Check local archives before starting either build, then recheck the
# exact bytes that go on the disc. Use one compiler tree at a time.
.PHONY: workshop workshop-extended
workshop workshop-extended: doctor
	@test -n "$$ORIGINALS" && test -n "$$PRIVATE_DISC" || { echo "Set ORIGINALS and PRIVATE_DISC outside the checkout"; exit 1; }
	python3 tools/system_profile.py "$$ORIGINALS" "$$PRIVATE_DISC" --check
	$(MAKE) profile-tools
	$(MAKE) $(if $(filter workshop-extended,$@),setup-extended,setup)
	python3 tools/system_profile.py "$$ORIGINALS" "$$PRIVATE_DISC" --with-apps $(if $(filter workshop-extended,$@),extended,standard)

.PHONY: update-disc
update-disc: check-toolchain
	@mkdir -p build/update-trial/updates
	python3 -B updates/illustrations.py build/update-trial/updates/Scenes.h
	@if [ -n "$(CLASSIC_SDK)" ]; then $(MAKE) pressview; elif [ ! -f build/PressView.bin ]; then echo "Set CLASSIC_SDK for the pinned PressView build"; exit 1; fi
	@cmp -s build/PressView.bin build/update-trial/PressView.bin || cp build/PressView.bin build/update-trial/PressView.bin
	docker run --rm --pull=never --platform linux/amd64 --network=none -v "$(CURDIR):/src:ro" -v "$(CURDIR)/build/update-trial:/src/build" -w /src "$(IMAGE)" sh -ec 'cmake -S . -B build -DBUILD_SHEEP_UPDATE=ON -DCMAKE_TOOLCHAIN_FILE=/Retro68-build/toolchain/powerpc-apple-macos/cmake/retroppc.toolchain.cmake -DCMAKE_BUILD_TYPE=Release && cmake --build build --parallel 2 --target SheepUpdate_APPL SheepPkg_APPL'
	python3 -B updates/media.py build/update-trial
	python3 -B tests/update_catalog.py build/update-trial

.PHONY: overview-test
overview-test: doctor
	mkdir -p build
	docker run --rm $(DOCKER_USER) --pull=never --platform linux/amd64 --network=none \
	  -v "$(CURDIR):/src:ro" -v "$(CURDIR)/build:/src/build" -w /src \
	  "$(IMAGE)" sh -ec 'cmake -S . -B build/overview -DBUILD_OVERVIEW=ON \
	      -DCMAKE_TOOLCHAIN_FILE=/Retro68-build/toolchain/powerpc-apple-macos/cmake/retroppc.toolchain.cmake \
	      -DCMAKE_BUILD_TYPE=Release && cmake --build build/overview --target SheepEditLab_APPL PaperDesk_APPL SheepOverview_APPL --parallel 2'
	python3 -B tools/warm.py build/overview/SheepEditLab.bin
	python3 -B tools/warm.py build/overview/SheepOverview.bin

.PHONY: edge-test
edge-test: doctor
	@mkdir -p build/edges
	docker run --rm $(DOCKER_USER) --pull=never --platform linux/amd64 --network=none \
		-v "$(CURDIR):/src:ro" -v "$(CURDIR)/build/edges:/src/build" \
		-w /src "$(IMAGE)" sh -ec 'cmake -S . -B build -DRUNTIME_PROBES=ON \
		-DCMAKE_TOOLCHAIN_FILE=/Retro68-build/toolchain/powerpc-apple-macos/cmake/retroppc.toolchain.cmake \
		-DCMAKE_BUILD_TYPE=Release && cmake --build build --parallel 2 --target EdgeTest_APPL'
	python3 -B tools/warm.py build/edges/EdgeTest.bin

.PHONY: first-app check-rust-ppc-toolchain first-app-rust test-rust-ppc rust-abi test-rust-abi test-rust-abi-negative batch-image-rust batch-image-faults test-batch-image
first-app: doctor
	@mkdir -p build/first-app
	docker run --rm --pull=never --platform linux/amd64 --network=none \
		-v "$(CURDIR):/src:ro" -v "$(CURDIR)/build/first-app:/src/build" \
		-w /src "$(IMAGE)" sh -ec 'cmake -S . -B build -DBUILD_FIRST_APP=ON \
		-DCMAKE_TOOLCHAIN_FILE=/Retro68-build/toolchain/powerpc-apple-macos/cmake/retroppc.toolchain.cmake \
		-DCMAKE_BUILD_TYPE=Release && cmake --build build --parallel 2 --target SheepCount_APPL'
	python3 -B tools/first_app.py

check-rust-ppc-toolchain:
	python3 -B tools/rust_ppc.py --check

first-app-rust: doctor check-rust-ppc-toolchain
	python3 -B tools/rust_ppc.py --build

test-rust-ppc:
	python3 -B tests/sheep_count_rust_host.py

rust-abi: doctor check-rust-ppc-toolchain
	python3 -B tools/rust_ppc.py --build --preset rust-abi

test-rust-abi:
	python3 -B tests/rust_abi_host.py

test-rust-abi-negative:
	python3 -B tests/rust_abi_negative.py

batch-image-rust: doctor check-rust-ppc-toolchain
	python3 -B tools/rust_ppc.py --build --preset batch-image-rust

batch-image-faults: doctor check-rust-ppc-toolchain
	python3 -B tools/rust_ppc.py --build --preset batch-image-faults

test-batch-image:
	python3 -B tests/batch_image_host.py

.PHONY: test-hybrid hybrid-app hybrid-sdk-snapshot
test-hybrid:
	@mkdir -p build/hybrid
	cc -std=c11 -Wall -Wextra -Werror -DSH_ENABLE_HOST_VALIDATION -Ikit/SheepHybrid kit/SheepHybrid/SheepHybrid.c tests/hybrid/test_sheephybrid.c -o build/hybrid/test_sheephybrid
	build/hybrid/test_sheephybrid
	python3 -B -m unittest -v tests/hybrid/test_pack_verify.py
	python3 -B -m unittest -v tests/hybrid/test_contract_snapshot_v10.py
	python3 -B -m unittest -v tests/hybrid/test_sim_host_v10.py
	python3 -B -m unittest -v tests/hybrid/test_tonecheck.py
	python3 -B -m unittest -v tests/hybrid/test_typecheck.py
	python3 -B -m unittest -v tests/hybrid/test_bouncerust.py
	python3 -B -m unittest -v tests/hybrid/test_build_app.py

hybrid-app: doctor
	@test -n "$(APP)" || { echo "Usage: make hybrid-app APP=<Name> WASM=<path.wasm> [REQ_FEATURES=0x4] [OPT_FEATURES=0x0] [FORMAT_MINOR=1] [ABI_MINOR=1] [HFS_IMAGE=...] [VOLUME_LABEL=...] [OUTPUT=...] [BUILD_DIR=...] [SIGN_KEY=... PUBLISHER_ID=...]"; exit 1; }
	python3 -B tools/hybrid/build_app.py "$(APP)" \
		$(if $(WASM),--wasm "$(WASM)") \
		$(if $(PAYLOAD),--payload "$(PAYLOAD)") \
		$(if $(PACKAGE_ID),--package-id "$(PACKAGE_ID)") \
		$(if $(APP_VERSION),--app-version "$(APP_VERSION)") \
		$(if $(REQ_FEATURES),--required-features "$(REQ_FEATURES)") \
		$(if $(OPT_FEATURES),--optional-features "$(OPT_FEATURES)") \
		$(if $(FORMAT_MINOR),--format-minor "$(FORMAT_MINOR)") \
		$(if $(ABI_MINOR),--module-abi-minor "$(ABI_MINOR)") \
		$(if $(MEM_MIB),--requested-mem-mib "$(MEM_MIB)") \
		$(if $(HFS_IMAGE),--hfs-image "$(HFS_IMAGE)") \
		$(if $(VOLUME_LABEL),--volume-label "$(VOLUME_LABEL)") \
		$(if $(OUTPUT),--output "$(OUTPUT)") \
		$(if $(BUILD_DIR),--build-dir "$(BUILD_DIR)") \
		$(if $(SIGN_KEY),--sign-key "$(SIGN_KEY)") \
		$(if $(PUBLISHER_ID),--publisher-id "$(PUBLISHER_ID)")

hybrid-sdk-snapshot:
	python3 -B tools/hybrid/export_sdk.py

# Opt-in SheepPhoto targets (never required by default test/build/package/test-hybrid).
.PHONY: sheepphoto-engine sheepphoto-app test-sheepphoto
sheepphoto-engine:
	bash apps/SheepPhoto/engine/build.sh

sheepphoto-app:
	python3 -B tools/hybrid/build_app.py SheepPhoto \
		--wasm "$${WASM:-build/photocraft/src/target/wasm32-unknown-unknown/wasm-release/sheepphoto_engine.wasm}" \
		--package-id dev.sheepstation.sheepphoto \
		--app-version 0.24.6 \
		--optional-features 0x0007 \
		--format-minor 1 \
		--module-abi-minor 1 \
		--requested-mem-mib 512 \
		--hfs-image "$${HFS_IMAGE:-out/hybrid-app/SheepPhoto/SheepPhoto.img}"

SP_TEST_FLAGS := -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -DSH_ENABLE_HOST_VALIDATION -DSP_HOST_TEST -DSHUI_HOST_TEST -Iapps/SheepPhoto -Iapps/SheepPhoto/ui -Ikit/SheepHybrid
SP_TEST_UI_SRC := apps/SheepPhoto/ui/shui_manifest.c apps/SheepPhoto/ui/shui_menu.c apps/SheepPhoto/ui/shui_dock.c apps/SheepPhoto/ui/shui_overlay.c apps/SheepPhoto/ui/shui_dialog.c
SP_TEST_CORE_SRC := apps/SheepPhoto/sp_state.c apps/SheepPhoto/sp_menus.c apps/SheepPhoto/sp_dialog.c apps/SheepPhoto/sp_docwin.c apps/SheepPhoto/sp_tools_ui.c apps/SheepPhoto/sp_layers_ui.c apps/SheepPhoto/sp_color_ui.c apps/SheepPhoto/sp_info_ui.c apps/SheepPhoto/sp_levels.c apps/SheepPhoto/sp_curves.c apps/SheepPhoto/sp_huesat.c apps/SheepPhoto/sp_colorbal.c apps/SheepPhoto/sp_canvassize.c apps/SheepPhoto/sp_gallery.c apps/SheepPhoto/sp_studios.c apps/SheepPhoto/sp_m10.c kit/SheepHybrid/SheepHybrid.c

test-sheepphoto:
	@mkdir -p build/sheepphoto-tests
	cc $(SP_TEST_FLAGS) $(SP_TEST_UI_SRC) tests/hybrid/test_sheephybridui_c.c -lm -o build/sheepphoto-tests/test_sheephybridui_c
	build/sheepphoto-tests/test_sheephybridui_c
	cc $(SP_TEST_FLAGS) apps/SheepPhoto/sp_state.c tests/hybrid/test_sheepphoto_state.c -lm -o build/sheepphoto-tests/test_sheepphoto_state
	build/sheepphoto-tests/test_sheepphoto_state
	cc $(SP_TEST_FLAGS) apps/SheepPhoto/sp_journal.c kit/SheepHybrid/SheepHybrid.c tests/hybrid/test_sheepphoto_journal.c -lm -o build/sheepphoto-tests/test_sheepphoto_journal
	build/sheepphoto-tests/test_sheepphoto_journal
	cc $(SP_TEST_FLAGS) $(SP_TEST_CORE_SRC) $(SP_TEST_UI_SRC) tests/hybrid/test_sheepphoto_m2.c -lm -o build/sheepphoto-tests/test_sheepphoto_m2
	build/sheepphoto-tests/test_sheepphoto_m2
	cc $(SP_TEST_FLAGS) $(SP_TEST_CORE_SRC) $(SP_TEST_UI_SRC) tests/hybrid/test_sheepphoto_m3.c -lm -o build/sheepphoto-tests/test_sheepphoto_m3
	build/sheepphoto-tests/test_sheepphoto_m3
	cc $(SP_TEST_FLAGS) $(SP_TEST_CORE_SRC) $(SP_TEST_UI_SRC) tests/hybrid/test_sheepphoto_m5_dialogs.c -lm -o build/sheepphoto-tests/test_sheepphoto_m5_dialogs
	$(if $(SP_SCHEMA_JSON),SP_SCHEMA_JSON="$(SP_SCHEMA_JSON)") build/sheepphoto-tests/test_sheepphoto_m5_dialogs
	cc $(SP_TEST_FLAGS) $(SP_TEST_CORE_SRC) $(SP_TEST_UI_SRC) tests/hybrid/test_sheepphoto_m5_workspace.c -lm -o build/sheepphoto-tests/test_sheepphoto_m5_workspace
	build/sheepphoto-tests/test_sheepphoto_m5_workspace
	cc $(SP_TEST_FLAGS) $(SP_TEST_CORE_SRC) $(SP_TEST_UI_SRC) tests/hybrid/test_sheepphoto_m9_studios.c -lm -o build/sheepphoto-tests/test_sheepphoto_m9_studios
	build/sheepphoto-tests/test_sheepphoto_m9_studios
	cc $(SP_TEST_FLAGS) $(SP_TEST_CORE_SRC) $(SP_TEST_UI_SRC) tests/hybrid/test_sheepphoto_m10.c -lm -o build/sheepphoto-tests/test_sheepphoto_m10
	build/sheepphoto-tests/test_sheepphoto_m10
	python3 -B -m unittest -v tests/hybrid/test_sheepphoto_wire.py
	python3 -B -m unittest -v tests/hybrid/test_sheephybridui_contract.py

.PHONY: harbor-watch
harbor-watch: doctor
	@mkdir -p build/harbor-watch
	docker run --rm --pull=never $(DOCKER_USER) --platform linux/amd64 --network=none \
		-v "$(CURDIR):/src:ro" -v "$(CURDIR)/build/harbor-watch:/src/build" \
		-w /src "$(IMAGE)" sh -ec 'cmake -S . -B build -DBUILD_HARBOR_WATCH=ON \
		-DCMAKE_TOOLCHAIN_FILE=/Retro68-build/toolchain/powerpc-apple-macos/cmake/retroppc.toolchain.cmake \
		-DCMAKE_BUILD_TYPE=Release && cmake --build build --parallel 2 --target HarborWatch_APPL'
	python3 -B tools/first_app.py --harbor-watch

# Optional offline browser playtest. Requires clang with a WebAssembly backend and wasm-ld.
WASM_CC ?= clang
.PHONY: harbor-browser
harbor-browser:
	@mkdir -p build/harbor-watch out/harbor-watch
	$(WASM_CC) --target=wasm32 -O2 -fno-builtin -nostdlib -Wl,--no-entry,--export-dynamic,--allow-undefined -o build/harbor-watch/watch.wasm apps/HarborWatch/Browser.c
	python3 -B -c 'from pathlib import Path; import base64; Path("out/harbor-watch/HarborWatch.html").write_text(Path("apps/HarborWatch/Browser.html").read_text().replace("HARBOR_WASM", base64.b64encode(Path("build/harbor-watch/watch.wasm").read_bytes()).decode()))'

# Programs for SheepStation's Guest Tools disc. Opt-in and separate from the suite.
# The source and output folders are fixed, so the bundle can name what it was built from.
.PHONY: guest-tools guest-tools-compile test-guest-tools
guest-tools-compile: check-toolchain
	@mkdir -p build/guest-tools
	docker run --rm --pull=never $(DOCKER_USER) --platform linux/amd64 --network=none \
		-v "$(CURDIR):/src:ro" -v "$(CURDIR)/build/guest-tools:/build" \
		-w /src "$(IMAGE)" sh -ec 'cmake -S guest-tools -B /build \
		-DCMAKE_TOOLCHAIN_FILE=/Retro68-build/toolchain/powerpc-apple-macos/cmake/retroppc.toolchain.cmake \
		-DCMAKE_BUILD_TYPE=Release && cmake --build /build --parallel 4'
guest-tools: check-toolchain
	python3 -B tools/guest_tools.py
	python3 -I -B tools/guest_tools_verify.py out/guest-tools
test-guest-tools: check-toolchain
	python3 -B tests/guest_tools_build.py

.PHONY: native-photo
native-photo: doctor
	@mkdir -p build/native-photo
	python3 -B tools/native_photo_deps.py
	cc -std=c11 -O2 -Wall -Wextra -Werror -Wno-unused-function -ffp-contract=off -isystem build/native-photo/stb tests/native_codec.c examples/NativePhoto/port.c -lm -o build/native-photo/test-codec
	build/native-photo/test-codec
	docker run --rm --pull=never $(DOCKER_USER) --platform linux/amd64 --network=none \
		-v "$(CURDIR):/src:ro" -v "$(CURDIR)/build/native-photo:/src/build" \
		-w /src "$(IMAGE)" sh -ec 'cmake -S . -B build -DBUILD_NATIVE_PHOTO=ON \
		-DCMAKE_TOOLCHAIN_FILE=/Retro68-build/toolchain/powerpc-apple-macos/cmake/retroppc.toolchain.cmake \
		-DCMAKE_BUILD_TYPE=Release && cmake --build build --parallel 2 --target NativePhoto_APPL'
	python3 -B tools/first_app.py --native-photo
