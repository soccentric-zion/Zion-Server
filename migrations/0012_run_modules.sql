-- Migration: 0012_run_modules
-- One row per module sent to the board; the run ends when all are finished.

CREATE TABLE IF NOT EXISTS run_modules (
    run_id    UUID    NOT NULL REFERENCES runs(id) ON DELETE CASCADE,
    module_id TEXT    NOT NULL,
    finished  BOOLEAN NOT NULL DEFAULT FALSE,
    PRIMARY KEY (run_id, module_id)
);
