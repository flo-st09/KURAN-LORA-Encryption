Import("env")

project_dir = env.subst("$PROJECT_DIR")
broken_project_dir = project_dir.replace("-L", "")

if broken_project_dir != project_dir:
    env_cls = env.__class__
    if not getattr(env_cls, "_kuran_libpath_patched", False):
        _orig_merge_flags = env_cls.MergeFlags

        def _patched_merge_flags(self, args, *pargs, **kwargs):
            if isinstance(args, dict) and "LIBPATH" in args:
                args = dict(args)
                args["LIBPATH"] = [
                    p.replace(broken_project_dir, project_dir, 1)
                    if isinstance(p, str) and p.startswith(broken_project_dir)
                    else p
                    for p in args["LIBPATH"]
                ]
            return _orig_merge_flags(self, args, *pargs, **kwargs)

        env_cls.MergeFlags = _patched_merge_flags
        env_cls._kuran_libpath_patched = True
