; Hand-written IR for prefix.sverd, as sverdc is meant to emit it (plan §7).
; No `reduce` here: the running sum keeps strict IEEE order.

define internal void @prefix_sum(ptr noalias readonly %x, i64 %x.n,
                                 ptr noalias %out, i64 %out.n) #0 {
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
  %s.next = fadd contract double %s, %xv
  %po = getelementptr inbounds double, ptr %out, i64 %k
  store double %s.next, ptr %po, align 8, !tbaa !10
  %k.next = add nuw nsw i64 %k, 1
  br label %head, !llvm.loop !3

exit:
  ret void
}

define void @k_prefix(i64 %n, ptr %x, ptr %out) #0 {
entry:
  call void @prefix_sum(ptr %x, i64 %n, ptr %out, i64 %n)
  ret void
}

declare i64 @llvm.smax.i64(i64, i64)

attributes #0 = { nounwind }

!1 = !{!"llvm.loop.mustprogress"}
!3 = distinct !{!3, !1}
!8 = !{!"Sverd TBAA"}
!9 = !{!"f64", !8, i64 0}
!10 = !{!9, !9, i64 0}
