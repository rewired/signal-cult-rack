def prepare(config, *, site, project_root):
    return {"VALUE": "site" if site else "offline"}
