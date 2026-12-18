const std = @import("std");

pub fn build(b: *std.Build) void {
    const target = b.standardTargetOptions(.{});
    const optimize = b.standardOptimizeOption(.{});

    const trainer_mod = b.createModule(.{
        .target = target,
        .optimize = optimize,
        .link_libcpp = true,
    });
    trainer_mod.addIncludePath(b.path("src"));
    trainer_mod.addCMacro("NUM_POS_FIELD", "4");
    trainer_mod.addCSourceFile(.{ .file = b.path("src/train_jagger.cc") });
    const trainer_exe = b.addExecutable(.{ .name = "train_jagger", .root_module = trainer_mod });
    b.installArtifact(trainer_exe);

    const prefix = std.Build.LazyPath{ .relative = .{ .base = .install_prefix, .sub_path = "lib/jagger/model/kwdlc" } };
    std.debug.print("{f}\n", .{prefix});

    const jagger_mod = b.createModule(.{
        .target = target,
        .optimize = optimize,
        .link_libcpp = true,
    });
    jagger_mod.addIncludePath(b.path("src"));
    jagger_mod.addCMacro("JAGGER_DEFAULT_MODEL", "\"./out/lib/jagger/model/kwdlc\"");
    jagger_mod.addCSourceFile(.{ .file = b.path("src/jagger.cc") });
    const jagger_exe = b.addExecutable(.{ .name = "jagger", .root_module = jagger_mod });
    b.installArtifact(jagger_exe);
}
