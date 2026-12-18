// Decompile the functions containing the given addresses (hex, comma separated) into the output file.
//   args: <out.txt> <addr,addr,...>
// @category REPENTOGON
import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.*;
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
                Address addr = toAddr(Long.parseLong(s.replace("0x", ""), 16));
                Function f = getFunctionContaining(addr);
                if (f == null) { w.println("// no function at " + s); continue; }
                w.println("// ===== " + s + " in " + f.getName() + " @ " + f.getEntryPoint());
                DecompileResults r = d.decompileFunction(f, 120, monitor);
                if (r != null && r.getDecompiledFunction() != null) w.println(r.getDecompiledFunction().getC());
                else w.println("// decompile failed");
            }
        }
    }
}
