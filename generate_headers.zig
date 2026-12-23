const std = @import("std");

pub fn main(init: std.process.Init) !void {
    const io = init.io;
    var args_iter = init.minimal.args.iterate();
    _ = args_iter.next();
    const filename = args_iter.next().?;
    const value = args_iter.next().?;

    const file = try std.Io.Dir.cwd().createFile(io, filename, .{});
    defer file.close(io);
    var writer = file.writer(io, &.{});
    try writer.interface.print(
        \\#define JAGGER_DEFAULT_MODEL "{s}"
        \\
    , .{value});
}
