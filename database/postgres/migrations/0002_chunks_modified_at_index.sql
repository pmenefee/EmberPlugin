-- Adds index support for chunk change tracking and sync workflows.

CREATE INDEX IF NOT EXISTS idx_chunks_modified_at
    ON public.chunks USING btree (modified_at);
