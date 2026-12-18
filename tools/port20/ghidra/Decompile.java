// Decompile the functions containing the given addresses into the output file.
//   args: <out.txt> <addr[@entry],addr[@entry],...>   (hex; entry = fallback function start to create)
// @category REPENTOGON
import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.*;
import ghidra.app.cmd.disassemble.DisassembleCommand;
import ghidra.app.cmd.function.CreateFunctionCmd;
import ghidra.program.model.listing.*;
import ghidra.program.model.address.*;
import java.io.*;

public class Decompile extends GhidraScript {
    @Override
    public void run() throws Exception {
        String[] a = getScriptArgs();
        DecompInterface d = new DecompInterface();
        d.openProgram(currentProgram);
        try (PrintWriter w = new PrintWriter(new FileWriter(a[0]))) {
            for (String s : a[1].split(",")) {
                String[] parts = s.split("@");
                Address addr = toAddr(Long.parseLong(parts[0].replace("0x", ""), 16));
                Function f = getFunctionContaining(addr);
                if (f == null && parts.length > 1) {
                    Address entry = toAddr(Long.parseLong(parts[1].replace("0x", ""), 16));
                    f = getFunctionAt(entry);
                    if (f == null) {
                        if (currentProgram.getListing().getInstructionAt(entry) == null) {
                            new DisassembleCommand(entry, null, true).applyTo(currentProgram, monitor);
                        }
                        new CreateFunctionCmd(entry).applyTo(currentProgram, monitor);
                        f = getFunctionAt(entry);
                    }
                }
                if (f == null) { w.println("// ===== " + parts[0] + " no function found"); continue; }
                w.println("// ===== " + parts[0] + " in " + f.getName() + " @ " + f.getEntryPoint());
                DecompileResults r = d.decompileFunction(f, 180, monitor);
                if (r != null && r.getDecompiledFunction() != null) w.println(r.getDecompiledFunction().getC());
                else w.println("// decompile failed: " + (r == null ? "null" : r.getErrorMessage()));
            }
        }
    }
}
