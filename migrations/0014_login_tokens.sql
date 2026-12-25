-- Migration: 0014_login_tokens
-- A login is an API token that expires; NULL is a token that does not.

ALTER TABLE api_tokens ADD COLUMN IF NOT EXISTS expires_at TIMESTAMPTZ;
