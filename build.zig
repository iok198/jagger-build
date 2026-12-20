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
    const gen_exe = b.addExecutable(.{
        .name = "generate_headers",
        .root_module = b.createModule(.{
            .target = b.graph.host,
            .optimize = optimize,
            .root_source_file = b.path("generate_headers.zig"),
        }),
    });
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

    const dict = b.option(std.Build.LazyPath, "dict", "Path of mecab-jumandic compatable dictionary") orelse b.path("mecab-jumandic-7.0-20130310");
    const kwdlc = b.option(std.Build.LazyPath, "kwdlc", "Path to KWDLC corpus") orelse b.path("KWDLC");
    const train_jagger_exe = b.addExecutable(.{
        .name = "run_train_jagger",
        .root_module = b.createModule(.{
            .target = b.graph.host,
            .optimize = optimize,
            .root_source_file = b.path("train_jagger.zig"),
        }),
    });

    const train_jagger_step = b.addRunArtifact(train_jagger_exe);
    const dict_out = train_jagger_step.addOutputFileArg2("dict", .{ .make_absolute = true });
    const train_out = train_jagger_step.addOutputFileArg2("train.JAG", .{ .make_absolute = true });
    train_jagger_step.addDirectoryArg2(dict, .{ .make_absolute = true });
    train_jagger_step.addDirectoryArg2(kwdlc, .{ .make_absolute = true });

    const call_train_step = b.addRunArtifact(trainer_exe);
    call_train_step.addArg("-m");
    const patterns = call_train_step.addOutputDirectoryArg2("jagger/model/kwdlc/", .{ .make_absolute = true });
    call_train_step.addArg("-d");
    call_train_step.addFileArg2(dict_out, .{ .make_absolute = true });
    call_train_step.addFileArg2(train_out, .{ .make_absolute = true });

    const train_step = b.step("train_jagger", "Run the training step for jagger");
    train_step.dependOn(&b.addInstallFileWithDir(dict_out, .lib, "jagger/model/kwdlc/dict").step);
    train_step.dependOn(&b.addInstallFileWithDir(train_out, .lib, "jagger/model/kwdlc/train.JAG").step);
    train_step.dependOn(&b.addInstallFileWithDir(patterns.path(b, "patterns.da"), .lib, "jagger/model/kwdlc/patterns.da").step);
    train_step.dependOn(&b.addInstallFileWithDir(patterns.path(b, "patterns"), .lib, "jagger/model/kwdlc/patterns").step);
    train_step.dependOn(&b.addInstallFileWithDir(patterns.path(b, "patterns.cp2i"), .lib, "jagger/model/kwdlc/patterns.cp2i").step);
    train_step.dependOn(&b.addInstallFileWithDir(patterns.path(b, "patterns.fs"), .lib, "jagger/model/kwdlc/patterns.fs").step);
    train_step.dependOn(&b.addInstallFileWithDir(patterns.path(b, "patterns"), .lib, "jagger/model/kwdlc/patterns").step);
    train_step.dependOn(&train_jagger_step.step);
    train_step.dependOn(&call_train_step.step);

    const call_jagger = b.addRunArtifact(jagger_exe);
    call_jagger.step.dependOn(train_step);
    call_jagger.addPassthruArgs();
    const jagger_step = b.step("jagger", "Call jagger");
    jagger_step.dependOn(&call_jagger.step);
}
