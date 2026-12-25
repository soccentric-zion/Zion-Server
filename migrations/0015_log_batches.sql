-- Migration: 0015_log_batches
-- The board log batches already stored, so that one sent again is not stored
-- again. A board that was flashed counts from 1 again, hence the time of the
-- first line.

CREATE TABLE IF NOT EXISTS log_batches (
    run_id        TEXT   NOT NULL,
    batch_seq     BIGINT NOT NULL,
    first_time_us BIGINT NOT NULL,
    PRIMARY KEY (run_id, batch_seq, first_time_us)
);
