import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.DecompInterface;
import ghidra.program.model.listing.Function;
import java.io.*;
public class DecompileInput extends GhidraScript {
 public void run() throws Exception {
  var d=new DecompInterface();d.openProgram(currentProgram);
  try(PrintWriter w=new PrintWriter(getScriptArgs()[0])){
   for(int i=1;i<getScriptArgs().length;i++){
    String a=getScriptArgs()[i];Function f=getFunctionAt(toAddr(a));if(f==null){w.println("MISSING "+a);continue;}
    w.println("ADDRESS "+a+" "+f.getName());var r=d.decompileFunction(f,60,monitor);w.println(r.decompileCompleted()?r.getDecompiledFunction().getC():r.getErrorMessage());
   }
  }finally{d.dispose();}
 }
}
