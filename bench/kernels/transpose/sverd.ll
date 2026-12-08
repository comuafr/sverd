; Hand-written IR for transpose.sverd, as sverdc is meant to emit it (plan §7).
; A rank-2 ColMajor view is (ptr noalias, extent0, extent1, lda).

define internal void @transpose(ptr noalias readonly %a, i64 %a.e0, i64 %a.e1, i64 %a.lda,
                                ptr noalias %b, i64 %b.e0, i64 %b.e1, i64 %b.lda) #0 {
entry:
  %jcnt = call i64 @llvm.smax.i64(i64 %b.e1, i64 0)
  %icnt = call i64 @llvm.smax.i64(i64 %b.e0, i64 0)
  br label %jhead

jhead:
  %j = phi i64 [ 0, %entry ], [ %j.next, %jlatch ]
  %jmore = icmp ult i64 %j, %jcnt
  br i1 %jmore, label %ihead, label %exit

ihead:
  %i = phi i64 [ 0, %jhead ], [ %i.next, %ibody ]
  %imore = icmp ult i64 %i, %icnt
  br i1 %imore, label %ibody, label %jlatch

ibody:
  ; a[j, i]
  %a.col = mul nsw i64 %i, %a.lda
  %a.off = add nsw i64 %j, %a.col
  %pa = getelementptr inbounds double, ptr %a, i64 %a.off
  %v = load double, ptr %pa, align 8, !tbaa !10, !llvm.access.group !2
  ; b[i, j]
  %b.col = mul nsw i64 %j, %b.lda
  %b.off = add nsw i64 %i, %b.col
  %pb = getelementptr inbounds double, ptr %b, i64 %b.off
  store double %v, ptr %pb, align 8, !tbaa !10, !llvm.access.group !2
  %i.next = add nuw nsw i64 %i, 1
  br label %ihead, !llvm.loop !3

jlatch:
  %j.next = add nuw nsw i64 %j, 1
  br label %jhead, !llvm.loop !5

exit:
  ret void
}

define void @k_transpose(i64 %n, ptr %a, ptr %b) #0 {
entry:
  call void @transpose(ptr %a, i64 %n, i64 %n, i64 %n, ptr %b, i64 %n, i64 %n, i64 %n)
  ret void
}

declare i64 @llvm.smax.i64(i64, i64)

attributes #0 = { nounwind }

!1 = !{!"llvm.loop.mustprogress"}
!2 = distinct !{}
!3 = distinct !{!3, !1, !4}
!4 = !{!"llvm.loop.parallel_accesses", !2}
!5 = distinct !{!5, !1, !4}
!8 = !{!"Sverd TBAA"}
!9 = !{!"f64", !8, i64 0}
!10 = !{!9, !9, i64 0}
