; Hand-written IR for dgemm.sverd, as sverdc is meant to emit it (plan §7).
; A rank-2 ColMajor view is (ptr noalias, extent0, extent1, lda).

define internal void @gemm(ptr noalias readonly %a, i64 %a.e0, i64 %a.e1, i64 %a.lda,
                           ptr noalias readonly %b, i64 %b.e0, i64 %b.e1, i64 %b.lda,
                           ptr noalias %c, i64 %c.e0, i64 %c.e1, i64 %c.lda) #0 {
entry:
  %jcnt = call i64 @llvm.smax.i64(i64 %c.e1, i64 0)
  %kcnt = call i64 @llvm.smax.i64(i64 %a.e1, i64 0)
  %icnt = call i64 @llvm.smax.i64(i64 %c.e0, i64 0)
  br label %jhead

jhead:
  %j = phi i64 [ 0, %entry ], [ %j.next, %jlatch ]
  %jmore = icmp ult i64 %j, %jcnt
  br i1 %jmore, label %khead, label %exit

khead:
  %k = phi i64 [ 0, %jhead ], [ %k.next, %klatch ]
  %kmore = icmp ult i64 %k, %kcnt
  br i1 %kmore, label %ihead, label %jlatch

ihead:
  %i = phi i64 [ 0, %khead ], [ %i.next, %ibody ]
  %imore = icmp ult i64 %i, %icnt
  br i1 %imore, label %ibody, label %klatch

ibody:
  ; a[i, k]
  %a.col = mul nsw i64 %k, %a.lda
  %a.off = add nsw i64 %i, %a.col
  %pa = getelementptr inbounds double, ptr %a, i64 %a.off
  %av = load double, ptr %pa, align 8, !tbaa !10
  ; b[k, j]
  %b.col = mul nsw i64 %j, %b.lda
  %b.off = add nsw i64 %k, %b.col
  %pb = getelementptr inbounds double, ptr %b, i64 %b.off
  %bv = load double, ptr %pb, align 8, !tbaa !10
  %ab = fmul contract double %av, %bv
  ; c[i, j] += ...
  %c.col = mul nsw i64 %j, %c.lda
  %c.off = add nsw i64 %i, %c.col
  %pc = getelementptr inbounds double, ptr %c, i64 %c.off
  %cv = load double, ptr %pc, align 8, !tbaa !10
  %r = fadd contract double %cv, %ab
  store double %r, ptr %pc, align 8, !tbaa !10
  %i.next = add nuw nsw i64 %i, 1
  br label %ihead, !llvm.loop !3

klatch:
  %k.next = add nuw nsw i64 %k, 1
  br label %khead, !llvm.loop !5

jlatch:
  %j.next = add nuw nsw i64 %j, 1
  br label %jhead, !llvm.loop !6

exit:
  ret void
}

define void @k_dgemm(i64 %n, ptr %a, ptr %b, ptr %c) #0 {
entry:
  call void @gemm(ptr %a, i64 %n, i64 %n, i64 %n, ptr %b, i64 %n, i64 %n, i64 %n,
                  ptr %c, i64 %n, i64 %n, i64 %n)
  ret void
}

declare i64 @llvm.smax.i64(i64, i64)

attributes #0 = { nounwind }

!1 = !{!"llvm.loop.mustprogress"}
!3 = distinct !{!3, !1}
!5 = distinct !{!5, !1}
!6 = distinct !{!6, !1}
!8 = !{!"Sverd TBAA"}
!9 = !{!"f64", !8, i64 0}
!10 = !{!9, !9, i64 0}
