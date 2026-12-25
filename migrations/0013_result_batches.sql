-- Migration: 0013_result_batches
-- The result batches already stored, so that one sent again is not stored again.

CREATE TABLE IF NOT EXISTS result_batches (
    run_id    UUID   NOT NULL REFERENCES runs(id) ON DELETE CASCADE,
    module_id TEXT   NOT NULL,
    batch_seq BIGINT NOT NULL,
    PRIMARY KEY (run_id, module_id, batch_seq)
);
