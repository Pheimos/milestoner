CREATE TABLE milestone (
    id INTEGER PRIMARY KEY,
    template_id INTEGER NOT NULL REFERENCES template (id) ON DELETE CASCADE,
    name TEXT NOT NULL,
    position INTEGER NOT NULL,
    UNIQUE (template_id, name)
);

CREATE TABLE session (
    id INTEGER PRIMARY KEY,
    template_id INTEGER NOT NULL REFERENCES template (id) ON DELETE CASCADE,
    name TEXT NOT NULL,
    created INTEGER NOT NULL,
    last_used INTEGER NOT NULL,
    elapsed INTEGER NOT NULL,
    UNIQUE (template_id, name)
);

CREATE TABLE milestone_time (
    id INTEGER PRIMARY KEY,
    session_id INTEGER NOT NULL REFERENCES session (id) ON DELETE CASCADE,
    milestone_id INTEGER NOT NULL REFERENCES milestone (id) ON DELETE CASCADE,
    time INTEGER NOT NULL,
    difference INTEGER,
    UNIQUE (session_id, milestone_id)
);
