// Export every function's entry and body ranges as JSON lines to the file given as script arg.
// @category REPENTOGON
import ghidra.app.script.GhidraScript;
import ghidra.program.model.listing.*;
import ghidra.program.model.address.*;
import java.io.*;

public class ExportFunctions extends GhidraScript {
    @Override
    public void run() throws Exception {
        String out = getScriptArgs()[0];
        try (PrintWriter w = new PrintWriter(new FileWriter(out))) {
            FunctionIterator it = currentProgram.getFunctionManager().getFunctions(true);
            while (it.hasNext()) {
                Function f = it.next();
                StringBuilder sb = new StringBuilder();
                sb.append("{\"entry\":").append(f.getEntryPoint().getOffset());
                sb.append(",\"name\":\"").append(f.getName().replace("\\", "\\\\").replace("\"", "'")).append("\"");
                sb.append(",\"ranges\":[");
                boolean first = true;
                for (AddressRange r : f.getBody()) {
                    if (!first) sb.append(",");
                    first = false;
                    sb.append("[").append(r.getMinAddress().getOffset()).append(",").append(r.getMaxAddress().getOffset()).append("]");
                }
                sb.append("]}");
                w.println(sb);
            }
        }
    }
}
