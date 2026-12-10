.PHONY: probe doctor build inspect smoke deploy logs baseline baseline-check benchmark-fixture benchmark-install benchmark-update benchmark-logs cedar-runtime cedar-probe cedar-test cedar-soak
.PHONY: frontend frontend-preview frontend-install frontend-update frontend-check frontend-discover frontend-logs frontend-package
.PHONY: frontend-test-deploy frontend-test-check frontend-test-logs

H700_IMAGE := ghcr.io/loveretro/h700-toolchain@sha256:9813792fa888861fb3f9c6fede8cf192ea276e8091d6cd9541033ba09627bb26

probe:
	@./scripts/probe-device.sh

doctor:
	@./scripts/phase1-device.sh doctor

build:
	@./scripts/build-h700.sh "$(H700_IMAGE)"

inspect:
	@cat build/h700/moonlight-smoke.elf.txt

smoke: build
	@./scripts/phase1-device.sh smoke

deploy: build
	@./scripts/phase1-device.sh deploy

logs:
	@./scripts/phase1-device.sh logs

baseline:
	@./scripts/build-baseline.sh

baseline-check:
	@./scripts/baseline-device.sh check

frontend:
	@sh ./scripts/build-frontend.sh "$(H700_IMAGE)"

frontend-preview:
	@sh ./scripts/build-frontend.sh mac
	@AP_WINDOW_WIDTH=720 AP_WINDOW_HEIGHT=480 ./build/phase5/moonlight-preview --preview

frontend-install: export HOST := $(HOST)
frontend-install: export HOST_LABEL := $(HOST_LABEL)
frontend-install: frontend
	@sh ./scripts/frontend-device.sh install "$$HOST" "$$HOST_LABEL"

frontend-update: frontend
	@sh ./scripts/frontend-device.sh update

frontend-check:
	@sh ./scripts/frontend-device.sh check

frontend-discover:
	@sh ./scripts/frontend-device.sh discover

frontend-logs:
	@sh ./scripts/frontend-device.sh logs

frontend-package: baseline frontend
	@sh ./scripts/frontend-device.sh package

frontend-test-deploy: baseline frontend
	@sh ./scripts/frontend-device.sh test-deploy

frontend-test-check:
	@sh ./scripts/frontend-device.sh test-check

frontend-test-logs:
	@sh ./scripts/frontend-device.sh test-logs

benchmark-fixture:
	@./scripts/generate-motion-fixture.sh

benchmark-install:
	@./scripts/benchmark-device.sh install

benchmark-update:
	@./scripts/benchmark-device.sh update

benchmark-logs:
	@./scripts/benchmark-device.sh logs

cedar-runtime:
	@sh ./scripts/phase3-cedar.sh runtime "$(H700_IMAGE)"

cedar-probe:
	@sh ./scripts/phase3-cedar.sh build "$(H700_IMAGE)"

cedar-test:
	@sh ./scripts/phase3-cedar.sh test

cedar-soak:
	@sh ./scripts/phase3-cedar.sh soak
