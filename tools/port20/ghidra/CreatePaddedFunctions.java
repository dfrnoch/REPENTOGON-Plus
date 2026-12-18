// Create functions at every 16-byte aligned .text address that follows int3 padding (MSVC layout)
// and is not yet inside a function. Helps with code only reachable through vtables / tables.
// @category REPENTOGON
import ghidra.app.script.GhidraScript;
import ghidra.app.cmd.disassemble.DisassembleCommand;
import ghidra.app.cmd.function.CreateFunctionCmd;
import ghidra.program.model.address.*;
import ghidra.program.model.mem.*;
import ghidra.program.model.listing.*;

public class CreatePaddedFunctions extends GhidraScript {
    @Override
    public void run() throws Exception {
        MemoryBlock text = currentProgram.getMemory().getBlock(".text");
        Address start = text.getStart(), end = text.getEnd();
        long s = ((start.getOffset() + 15) & ~15L) + 16;
        int created = 0;
        Listing listing = currentProgram.getListing();
        for (long a = s; a < end.getOffset(); a += 16) {
            Address addr = toAddr(a);
            byte prev = getByte(toAddr(a - 1));
            byte cur = getByte(addr);
            if (prev != (byte) 0xCC || cur == (byte) 0xCC) continue;
            if (getFunctionContaining(addr) != null) continue;
            if (listing.getInstructionAt(addr) == null) {
                if (listing.getDataContaining(addr) != null) continue;
                DisassembleCommand cmd = new DisassembleCommand(addr, null, true);
                cmd.applyTo(currentProgram, monitor);
                if (listing.getInstructionAt(addr) == null) continue;
            }
            CreateFunctionCmd fc = new CreateFunctionCmd(addr);
            if (fc.applyTo(currentProgram, monitor)) created++;
            if ((a & 0xFFFF) == 0) monitor.setMessage("at " + addr + " created " + created);
        }
        println("CreatePaddedFunctions: created " + created);
    }
}
