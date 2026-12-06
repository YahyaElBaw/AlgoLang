// lsp/Server.h - single-threaded LSP 3.17 JSON-RPC server over stdio.
#pragma once

namespace algo::lsp {

// Runs the LSP stdio event loop until exit notification or EOF.
// Returns 0 after clean shutdown + exit, or 1 if exited without shutdown.
int runServer();

} // namespace algo::lsp
