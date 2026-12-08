; Hand-written IR for expsum.sverd, as sverdc is meant to emit it (plan §7).
; `exp` is the LLVM intrinsic; the vector variant comes from -fveclib.

define internal double @expsum(ptr noalias readonly %x, i64 %x.n) #1 {
entry:
  %cnt = call i64 @llvm.smax.i64(i64 %x.n, i64 0)
  br label %head

head:
  %k = phi i64 [ 0, %entry ], [ %k.next, %body ]
  %s = phi double [ 0.0, %entry ], [ %s.next, %body ]
  %more = icmp ult i64 %k, %cnt
  br i1 %more, label %body, label %exit

body:
  %px = getelementptr inbounds double, ptr %x, i64 %k
  %xv = load double, ptr %px, align 8, !tbaa !10
  %e = call double @llvm.exp.f64(double %xv)
  %s.next = fadd reassoc nsz contract double %s, %e
  %k.next = add nuw nsw i64 %k, 1
  br label %head, !llvm.loop !3

exit:
  ret double %s
}

define double @k_expsum(i64 %n, ptr %x) #0 {
entry:
  %r = call double @expsum(ptr %x, i64 %n)
  ret double %r
}

declare i64 @llvm.smax.i64(i64, i64)
declare double @llvm.exp.f64(double)

attributes #0 = { nounwind }
attributes #1 = { nounwind nosync nofree willreturn memory(argmem: read) }

!1 = !{!"llvm.loop.mustprogress"}
!3 = distinct !{!3, !1}
!8 = !{!"Sverd TBAA"}
!9 = !{!"f64", !8, i64 0}
!10 = !{!9, !9, i64 0}
