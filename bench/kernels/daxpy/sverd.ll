; Hand-written IR for daxpy.sverd, as sverdc is meant to emit it (plan §7).

; axpy<f64>. Views are scalarised: (ptr noalias, extent).
define internal void @axpy.f64(double %a, ptr noalias readonly %x, i64 %x.n,
                               ptr noalias %y, i64 %y.n) #0 {
entry:
  %cnt = call i64 @llvm.smax.i64(i64 %x.n, i64 0)
  br label %head

head:
  %k = phi i64 [ 0, %entry ], [ %k.next, %body ]
  %more = icmp ult i64 %k, %cnt
  br i1 %more, label %body, label %exit

body:
  %px = getelementptr inbounds double, ptr %x, i64 %k
  %xv = load double, ptr %px, align 8, !tbaa !10, !llvm.access.group !2
  %ax = fmul contract double %a, %xv
  %py = getelementptr inbounds double, ptr %y, i64 %k
  %yv = load double, ptr %py, align 8, !tbaa !10, !llvm.access.group !2
  %r = fadd contract double %yv, %ax
  store double %r, ptr %py, align 8, !tbaa !10, !llvm.access.group !2
  %k.next = add nuw nsw i64 %k, 1
  br label %head, !llvm.loop !3

exit:
  ret void
}

define void @k_daxpy(i64 %n, double %a, ptr %x, ptr %y) #0 {
entry:
  call void @axpy.f64(double %a, ptr %x, i64 %n, ptr %y, i64 %n)
  ret void
}

declare i64 @llvm.smax.i64(i64, i64)

attributes #0 = { nounwind }

!1 = !{!"llvm.loop.mustprogress"}
!2 = distinct !{}
!3 = distinct !{!3, !1, !4}
!4 = !{!"llvm.loop.parallel_accesses", !2}
!8 = !{!"Sverd TBAA"}
!9 = !{!"f64", !8, i64 0}
!10 = !{!9, !9, i64 0}
