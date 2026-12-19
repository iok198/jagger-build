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

    const model_prefix = b.graph.path(.install_lib, "jagger/model/kwdlc");
    const gen_mod = b.createModule(.{
        .target = b.graph.host,
        .optimize = optimize,
        .root_source_file = b.path("generate_headers.zig"),
    });
    const gen_exe = b.addExecutable(.{ .name = "generate_headers", .root_module = gen_mod });
    const gen_step = b.addRunArtifact(gen_exe);
    const gen_out = gen_step.addOutputFileArg2("config.h", .{ .make_absolute = true });
    gen_step.addDirectoryArg2(model_prefix, .{ .make_absolute = true });

    const jagger_mod = b.createModule(.{
        .target = target,
        .optimize = optimize,
        .link_libcpp = true,
    });
    jagger_mod.addIncludePath(gen_out.dirname());
    jagger_mod.addIncludePath(b.path("src"));
    jagger_mod.addCMacro("HAVE_CONFIG_H", "1");
    jagger_mod.addCSourceFile(.{ .file = b.path("src/jagger.cc") });
    const jagger_exe = b.addExecutable(.{ .name = "jagger", .root_module = jagger_mod });
    b.installArtifact(jagger_exe);
}
