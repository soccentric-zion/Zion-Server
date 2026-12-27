# Changelog

Notable changes to this repository, newest first.

## Unreleased

- Add the proprietary license notice, contributing guide, security policy and this changelog.

## 2026-12-27

- Standardise README and add getting started guide and system diagram

## 2026-12-25

- Report the board's name and model
- Check bookmark owners and bad login requests
- Correct the documented status codes
- Add routes to manage thresholds
- Send one notification per failing test in a run
- Only let users revoke their own tokens
- Answer correctly for unknown ids
- Raise notifications when results arrive
- Build JSON safely
- Reject invalid list filters and ids
- Reject bad requests instead of failing
- Fix updating the board details
- Stop run ids being used to inject SQL
- Describe all the server routes
- Remove entries for things the server does not do
- Correct the server Dockerfile note
- Remove the old compose files
- Write the steps to set up validation
- Start the server and dashboard with one command
- Stop asking for a secret that is not used
- Keep unsent logs after a restart
- Record what the clean-up deletes
- Use the saved retention settings
- Let results be listed newest first
- Save the retention settings
- Allow the dashboard's address
- Fix encrypted connections between board and server
- Answer not found for a bad run id
- Keep runs going when the server restarts
- Fix the database backup
- Save alert rules and raise alerts
- Run scheduled tests at the right time
- Fix saving schedules
- Remove the update screens that did nothing
- Remove the server test service that faked results
- Collect board logs and show them
- Require a login to use the server
- Create the admin account on first start
- Show results live while a test runs
- Describe the login and live result contract
- Count only the matching logs
- Say the board already exists
- Let the dashboard reach the server from the browser
- Mark runs as failed when the board restarted
- Do not store the same result twice
- Make pause and resume work on the board
- Stop the test on the board when a run is cancelled
- Report why a board refused a run
- Mark a run finished only when all tests are done
- Send test runs from the server to the board
- Save the full test selection with each run
- Show whether the board is really connected
- Use the same test mode names everywhere
- Show the real module list in the server
- Fix the notifications and API description pages
- Keep the full result data when saving
- Fix saving runs, configs, templates and the board
- Stop the server crashing when a list has one or no filters
- Create the database tables correctly on first start

## 2026-12-23

- Switch license from MIT to AGPL-3.0, with a production license option

## 2026-12-04

- build: no-sudo setup; .basecamp.yml runs make only
- ci: install docker-buildx for BuildKit builds [skip ci]
- ci: set up Basecamp pipeline for a clean runner [skip ci]

## 2026-12-03

- Remove .github folder [skip ci]
- Add Basecamp pipeline [skip ci]

## 2026-12-02

- build: make the Docker build the default make target

## 2026-12-01

- Initial public release of Zion-Server
