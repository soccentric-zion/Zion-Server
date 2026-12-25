-- Migration: 0011_mode_names
-- One name per HAL ExecutionMode, the ones the Dashboard sends:
--   1 SINGLE_SHOT = single_shot    3 MONITORING  = monitoring
--   2 LONG_TERM   = long_run       4 EVENT_BASED = event

ALTER TABLE test_configs DROP CONSTRAINT IF EXISTS test_configs_mode_check;
ALTER TABLE templates    DROP CONSTRAINT IF EXISTS templates_mode_check;

UPDATE test_configs SET mode = 'long_run' WHERE mode = 'long_term';
UPDATE test_configs SET mode = 'event'    WHERE mode = 'event_based';
UPDATE templates    SET mode = 'long_run' WHERE mode = 'long_term';
UPDATE templates    SET mode = 'event'    WHERE mode = 'event_based';
UPDATE runs         SET mode = 'long_run' WHERE mode = 'long_term';
UPDATE runs         SET mode = 'event'    WHERE mode = 'event_based';

-- Results from the board were stored with the bare ExecutionMode number.
UPDATE results SET mode = CASE mode
    WHEN '1' THEN 'single_shot' WHEN '2' THEN 'long_run'
    WHEN '3' THEN 'monitoring'  WHEN '4' THEN 'event'
    WHEN 'long_term' THEN 'long_run' WHEN 'event_based' THEN 'event'
    ELSE mode END;

ALTER TABLE test_configs ADD CONSTRAINT test_configs_mode_check
    CHECK (mode IN ('single_shot', 'long_run', 'monitoring', 'event'));
ALTER TABLE templates ADD CONSTRAINT templates_mode_check
    CHECK (mode IN ('single_shot', 'long_run', 'monitoring', 'event'));
